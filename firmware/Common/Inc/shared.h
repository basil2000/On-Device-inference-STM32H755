/**
  ******************************************************************************
  * @file    shared.h
  * @brief   Definitions shared by the Cortex-M7 and Cortex-M4 projects:
  *          HSEM IDs, shared data types, and the shared control block in SRAM4.
  *          Follows DESIGN.md section 5.4.
  ******************************************************************************
  */
#ifndef SHARED_H
#define SHARED_H

#include <stdint.h>

/* ---------------------------------------------------------------------------
 * Image / vision constants (DESIGN.md 5.4)
 * ------------------------------------------------------------------------- */
#define FRAME_W        160
#define FRAME_H        120
#define FRAME_BYTES    (FRAME_W * FRAME_H)    /* 19200 */
#define NUM_SLOTS      6
#define CROP_SIZE      64
#define VOTE_THRESHOLD 4
#define CHUNK_MAX      4096

/* ---------------------------------------------------------------------------
 * Hardware semaphore (HSEM) IDs used as doorbells between the cores.
 * The data always lives in shared memory; the HSEM only says "go look".
 * ------------------------------------------------------------------------- */
#define HSEM_CM7_READY  0U   /* M7 -> M4 (also used by the CubeMX boot sync) */
#define HSEM_JOB        1U   /* M4 -> M7 */
#define HSEM_RESULT     2U   /* M7 -> M4 */

/* ---------------------------------------------------------------------------
 * Shared types
 * ------------------------------------------------------------------------- */
typedef enum { JOB_NONE = 0, JOB_PENDING, JOB_RUNNING, JOB_DONE, JOB_ERROR } job_status_t;
typedef enum { DEC_NONE = 0, DEC_MATCH, DEC_NO_MATCH } decision_t;

typedef struct { uint8_t found, x, y, w, h; } face_box_t;   /* 160x120 coords */

/* SRAM1 0x3000_0000: the 6 image slots (160x120 grayscale each).
 * Written by the M4 after shrinking, read by the M7. The M4 linker script
 * leaves SRAM1 out of its RAM, so nothing else is placed here.
 * slot_valid_mask (below) says which slots hold a finished photo. */
#define FRAME_STORE_ADDR   0x30000000UL
typedef struct { uint8_t px[NUM_SLOTS][FRAME_BYTES]; } frame_store_t;
#define FRAME_STORE   ((frame_store_t *) FRAME_STORE_ADDR)

/* Shared control block (mailbox) in SRAM4 at 0x3800_0000.
 * Neither core's linker script places anything there, so we use it through
 * a fixed pointer. It must be non-cacheable on the M7 once the M7's D-cache
 * is enabled (DESIGN.md 5.3); today the D-cache is still off. */
#define SHARED_CTRL_ADDR   0x38000000UL
#define SHARED_MAGIC       0xFACEFACEUL

typedef struct {
    volatile uint32_t     magic;            /* SHARED_MAGIC once the M7 has initialised it */
    volatile uint32_t     cm7_ready;
    /* Pipelined processing (DESIGN.md 7.10). The M4 owns session_id and the mask;
       the M7 stamps every result it writes with the session it belongs to. */
    volatile uint32_t     session_id;       /* +1 on arm and when a session is retired */
    volatile uint8_t      slot_valid_mask;  /* bit i = slot i stored, current session */
    volatile uint16_t     src_w[NUM_SLOTS], src_h[NUM_SLOTS];  /* original photo size */
    volatile job_status_t status;
    volatile decision_t   decision;
    volatile uint8_t      yes_votes;
    volatile face_box_t   box[NUM_SLOTS];
    volatile int8_t       score_q[NUM_SLOTS];
    volatile uint32_t     detect_cycles[NUM_SLOTS];
    volatile uint32_t     classify_cycles[NUM_SLOTS];
    volatile uint32_t     res_sid[NUM_SLOTS];  /* session of box/score/cycles [i] (M7) */
    volatile uint32_t     result_sid;          /* session of decision/votes/status (M7) */
    volatile uint32_t     m7_discards;         /* slots dropped: session changed (M7) */

} shared_ctrl_t;

#define SHARED_CTRL   ((shared_ctrl_t *) SHARED_CTRL_ADDR)

#endif /* SHARED_H */
