/**
  ******************************************************************************
  * @file    job_fsm.h
  * @brief   FSM-6: the Cortex-M7 job controller (DESIGN.md 7.6).
  ******************************************************************************
  */
#ifndef JOB_FSM_H
#define JOB_FSM_H

#include <stdint.h>

/* MPU (SRAM4 mailbox non-cacheable) + I/D caches on (DESIGN.md 5.3). */
void job_mpu_and_caches(void);

/* After the M4 is awake: cycle counter, SRAM1 clock, CRC table, HSEM_JOB
   notification. */
void job_init(void);

/* READY (row 4): cm7_ready = 1, ring HSEM_CM7_READY. */
void job_announce_ready(void);

/* Main loop: run a pending job, otherwise sleep until the next interrupt. */
void job_poll(void);

/* From HAL_HSEM_FreeCallback (interrupt). */
void job_on_hsem(uint32_t sem_mask);

#endif /* JOB_FSM_H */
