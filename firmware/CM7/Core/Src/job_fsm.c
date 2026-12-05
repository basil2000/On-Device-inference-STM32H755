/**
  ******************************************************************************
  * @file    job_fsm.c
  * @brief   FSM-6: the Cortex-M7 job controller (DESIGN.md 7.6).
  *
  *  BOOT -> READY -> WAIT_JOB -> PREPARE -> PROCESS (x6) -> PUBLISH -> WAIT_JOB
  *
  *  M6 version: PROCESS computes the CRC-32 of each 160x120 slot instead of
  *  running the vision pipeline (FSM-7), and there is no INIT/SELF_TEST of the
  *  cascade + CNN yet and no DECIDE (decision stays DEC_NONE). Those are added
  *  with the detector and the classifier.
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

static volatile uint8_t job_pending;   /* set by the HSEM interrupt */
static uint32_t crc_table[256];

/* ---------------- CRC-32 (IEEE, = zlib.crc32), table-driven ---------------- */
static void crc_init(void)
{
  for (uint32_t n = 0; n < 256U; n++)
  {
    uint32_t c = n;
    for (int k = 0; k < 8; k++)
    {
      c = (c & 1U) ? (0xEDB88320UL ^ (c >> 1)) : (c >> 1);
    }
    crc_table[n] = c;
  }
}

static uint32_t crc32_sw(const uint8_t *p, uint32_t n)
{
  uint32_t c = 0xFFFFFFFFUL;
  while (n--)
  {
    c = crc_table[(c ^ *p++) & 0xFFU] ^ (c >> 8);
  }
  return c ^ 0xFFFFFFFFUL;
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
  crc_init();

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
      SHARED_CTRL->slot_crc[i]      = crc32_sw(FRAME_STORE->px[i], FRAME_BYTES);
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
