/**
  ******************************************************************************
  * @file    job_fsm.c
  * @brief   FSM-6: the Cortex-M7 job controller (DESIGN.md 7.6).
  *
  *  BOOT -> READY -> WAIT_JOB -> PREPARE -> PROCESS (x6) -> PUBLISH -> WAIT_JOB
  *
  *  M8 version: PROCESS runs the first stages of FSM-7 on each 160x120 slot:
  *  copy the slot into M7 memory, EQUALIZE, DETECT + GROUP (Viola-Jones,
  *  Common/vision), keep the largest face. CROP / CLASSIFY, the INIT /
  *  SELF_TEST of the CNN and DECIDE (decision stays DEC_NONE) come with the
  *  classifier.
  *
  *  Cache coherency (DESIGN.md 5.3): the M7 has a data cache, the M4 does not.
  *  - SRAM4 (the mailbox, SHARED_CTRL) is made non-cacheable with the MPU, so
  *    every read/write of it goes straight to memory.
  *  - The slots in SRAM1 are cacheable (fast to read); before reading slot i the
  *    M7 invalidates that address range, so no stale cached copy of an earlier
  *    session's pixels can be used.
  ******************************************************************************
  */
#include "job_fsm.h"
#include "main.h"
#include "../../../Common/Inc/shared.h"
#include "../../../Common/vision/vision.h"
#include <string.h>

static volatile uint8_t job_pending;   /* set by the HSEM interrupt */

/* Working copy of one slot in M7 memory (AXI SRAM, cached): the detector reads
   the image many times, and SRAM1 (D2 domain) is slow to reach from the M7. */
static uint8_t frame[FRAME_BYTES] __attribute__((aligned(32)));

/* Same settings as the Mac test (tools/test_detector.py, DESIGN.md 7.7). */
static const vj_params_t det_params = { 1.1f, 3, 24, 0 };

/* EQUALIZE, DETECT + GROUP on slot i; store the largest face (or found = 0). */
static void detect_slot(uint32_t i)
{
  vj_box_t boxes[16];
  int n;

  memcpy(frame, (const void *)FRAME_STORE->px[i], FRAME_BYTES);
  vj_equalize(frame, frame, FRAME_BYTES);
  n = vj_detect(&vj_frontalface, frame, FRAME_W, FRAME_H, &det_params, boxes, 16, NULL);

  int best = -1, best_area = 0;
  for (int k = 0; k < n; k++)
  {
    int area = boxes[k].w * boxes[k].h;
    if (area > best_area) { best_area = area; best = k; }
  }
  if (best >= 0)
  {
    SHARED_CTRL->box[i].found = 1;
    SHARED_CTRL->box[i].x = (uint8_t)boxes[best].x;
    SHARED_CTRL->box[i].y = (uint8_t)boxes[best].y;
    SHARED_CTRL->box[i].w = (uint8_t)boxes[best].w;
    SHARED_CTRL->box[i].h = (uint8_t)boxes[best].h;
  }
  else
  {
    SHARED_CTRL->box[i].found = 0;
    SHARED_CTRL->box[i].x = SHARED_CTRL->box[i].y = 0;
    SHARED_CTRL->box[i].w = SHARED_CTRL->box[i].h = 0;
  }
}

/* ---------------- setup ---------------- */
void job_mpu_and_caches(void)
{
  MPU_Region_InitTypeDef r = {0};

  HAL_MPU_Disable();
  /* Region 0: SRAM4 0x3800_0000, 64 KB = the shared mailbox.
     TEX=1, C=0, B=0: normal memory, not cacheable; shareable; no code. */
  r.Enable           = MPU_REGION_ENABLE;
  r.Number           = MPU_REGION_NUMBER0;
  r.BaseAddress      = SHARED_CTRL_ADDR;
  r.Size             = MPU_REGION_SIZE_64KB;
  r.SubRegionDisable = 0x00;
  r.TypeExtField     = MPU_TEX_LEVEL1;
  r.AccessPermission = MPU_REGION_FULL_ACCESS;
  r.DisableExec      = MPU_INSTRUCTION_ACCESS_DISABLE;
  r.IsShareable      = MPU_ACCESS_SHAREABLE;
  r.IsCacheable      = MPU_ACCESS_NOT_CACHEABLE;
  r.IsBufferable     = MPU_ACCESS_NOT_BUFFERABLE;
  HAL_MPU_ConfigRegion(&r);
  /* Everything else keeps the default memory map. */
  HAL_MPU_Enable(MPU_PRIVILEGED_DEFAULT);

  SCB_EnableICache();
  SCB_EnableDCache();
}

void job_init(void)
{
  /* Cycle counter for timing each stage (DESIGN.md 4, DWT). */
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  DWT->LAR = 0xC5ACCE55UL;            /* unlock (needed on the Cortex-M7) */
  DWT->CYCCNT = 0;
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

  /* The M7 sleeps (WFI) while waiting for a job. Without this the debug
     clocks stop in sleep, and the debugger / programmer can no longer reach
     the M7 (hot-plug reset, register reads, CubeIDE debugging fail with
     "Unable to read device id"). Costs a negligible amount of power. */
  HAL_DBGMCU_EnableDBGSleepMode();

  __HAL_RCC_D2SRAM1_CLK_ENABLE();     /* the slots are in SRAM1 (D2 domain) */

  /* Be interrupted when the M4 releases HSEM_JOB ("6 photos are ready"). */
  __HAL_HSEM_CLEAR_FLAG(__HAL_HSEM_SEMID_TO_MASK(HSEM_JOB));
  HAL_HSEM_ActivateNotification(__HAL_HSEM_SEMID_TO_MASK(HSEM_JOB));
}

void job_announce_ready(void)                                       /* row 4 */
{
  SHARED_CTRL->cm7_ready = 1;
  __DMB();
  if (HAL_HSEM_FastTake(HSEM_CM7_READY) == HAL_OK)
  {
    HAL_HSEM_Release(HSEM_CM7_READY, 0);
  }
}

/* ---------------- the job ---------------- */
static void run_job(void)
{
  /* PREPARE (rows 5, 6) */
  if (SHARED_CTRL->magic != SHARED_MAGIC || SHARED_CTRL->slot_valid_mask != 0x3FU)
  {
    SHARED_CTRL->status = JOB_ERROR;
  }
  else
  {
    SHARED_CTRL->status = JOB_RUNNING;
    for (uint32_t i = 0; i < NUM_SLOTS; i++)                       /* row 7 */
    {
      uint32_t t0 = DWT->CYCCNT;
      SCB_InvalidateDCache_by_Addr((void *)FRAME_STORE->px[i], FRAME_BYTES);
      detect_slot(i);
      SHARED_CTRL->detect_cycles[i] = DWT->CYCCNT - t0;
    }
    SHARED_CTRL->decision  = DEC_NONE;   /* DECIDE (row 8) comes with the CNN */
    SHARED_CTRL->yes_votes = 0;
    SHARED_CTRL->status    = JOB_DONE;
  }

  /* PUBLISH (row 9) */
  __DMB();
  if (HAL_HSEM_FastTake(HSEM_RESULT) == HAL_OK)
  {
    HAL_HSEM_Release(HSEM_RESULT, 0);
  }
}

void job_poll(void)
{
  if (job_pending)
  {
    job_pending = 0;
    run_job();
  }
  else
  {
    __WFI();      /* WAIT_JOB: sleep until an interrupt (SysTick, HSEM) */
  }
}

void job_on_hsem(uint32_t sem_mask)
{
  if (sem_mask & __HAL_HSEM_SEMID_TO_MASK(HSEM_JOB))
  {
    job_pending = 1;                                               /* row 5 */
    /* HAL_HSEM_IRQHandler switched the notification off; switch it back on. */
    HAL_HSEM_ActivateNotification(__HAL_HSEM_SEMID_TO_MASK(HSEM_JOB));
  }
}
