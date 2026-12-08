/**
  ******************************************************************************
  * @file    session_fsm.c
  * @brief   FSM-1: session controller (DESIGN.md 7.1).
  *
  *  WAIT_CM7 -> IDLE -> ARMED -> PROC_WAIT -> SHOW_RESULT -> IDLE
  *                 ^       \__________________________ ERROR (3 s) __/
  *
  *  Rows of the DESIGN.md 7.1 table:
  *    #1  BOOT        init done                -> WAIT_CM7 (session_init)
  *    #2  WAIT_CM7    EV_CM7_READY / cm7_ready -> send READY, IDLE
  *    #3  WAIT_CM7    3 s                      -> send ERR CM7, ERROR
  *    #4  IDLE        EV_BTN                   -> n = 0, mask = 0, DMB, session_id++, ARMED
  *    #5  IDLE        PHOTO_* frame            -> NAK <slot> - NOT_ARMED
  *    #6  ARMED       PHOTO_* frame            -> FSM-3, reset inactivity timer
  *    #7  ARMED       EV_PHOTO_OK [n < 5]      -> DMB, set slot bit, DMB, ring HSEM_JOB, n++
  *                                                (the M7 processes the photo while the next
  *                                                 one arrives, DESIGN.md 7.10)
  *    #8  ARMED       EV_PHOTO_FAIL            -> (FSM-3 already sent the NAK)
  *    #9  ARMED       EV_PHOTO_OK [n == 5]     -> as #7, then PROC_WAIT
  *    #10 ARMED       EV_BTN / CANCEL          -> FSM-3 abort, CANCELLED, IDLE
  *    #11 ARMED       60 s without data        -> FSM-3 abort, ERR TIMEOUT, ERROR
  *    #12 PROC_WAIT   EV_RESULT [DONE]         -> (only if result_sid == session_id)
  *                                                send results, SHOW_RESULT:
  *                                                6 x "FACE <slot> x y w h <score>" or
  *                                                    "FACE <slot> NONE",
  *                                                6 x "TIME <slot> <detect us> <classify us>",
  *                                                "RESULT <MATCH|NO_MATCH> <yes>/6"
  *    #13 PROC_WAIT   EV_RESULT [ERROR] / 5 s  -> ERR PROC, ERROR
  *    #14 PROC_WAIT   PHOTO_* frame            -> NAK <slot> - BUSY
  *    #15 PROC_WAIT   EV_BTN                   -> ignored
  *    #16 SHOW_RESULT 5 s                      -> IDLE
  *    #17 SHOW_RESULT EV_BTN                   -> same as #4
  *    #18 ERROR       3 s                      -> IDLE
  *    #18b ERROR      EV_BTN                   -> same as #4 (one press starts again)
  *  Cancel (#10), timeout (#11) and errors (#3, #13) also retire the session:
  *  mask = 0, DMB, session_id++, so results the M7 is still producing are ignored.
  *  LEDs (FSM-5): READY green, ARMED yellow, PROC_WAIT yellow blinking; the
  *  outcome (MATCH green blinking, NO_MATCH red blinking, ERROR red) stays
  *  until the next ARMED, also while the session is back in IDLE.
  *    any state: PING -> PONG; DUMP -> slot pixels or NAK EMPTY;
  *               bad frame -> NAK <slot|-> <seq|-> <HDR|CRC|TIMEOUT>
  ******************************************************************************
  */
#include "session_fsm.h"
#include "serial.h"
#include "parser_fsm.h"
#include "photo_rx_fsm.h"
#include "led_fsm.h"
#include "main.h"           /* HAL_GetTick, HSEM */
#include "../../../Common/Inc/shared.h"
#include <stdio.h>

#define CM7_TIMEOUT_MS    3000U    /* row 3  */
#define ARMED_TIMEOUT_MS 60000U    /* row 11 */
#define PROC_TIMEOUT_MS   5000U    /* row 13 */
#define SHOW_MS           5000U    /* row 16 */
#define ERROR_MS          3000U    /* row 18 */

typedef enum { S_WAIT_CM7, S_IDLE, S_ARMED, S_PROC_WAIT, S_SHOW_RESULT, S_ERROR } sstate_t;

static sstate_t state;
static uint8_t  n;               /* photos stored in this session (0..6) */
static uint32_t t_state;         /* when the current state was entered */
static uint32_t last_activity_ms;
static led_pattern_t outcome = PAT_READY;   /* last result shown, until the next arm */

/* FSM-5 pattern for each session state (DESIGN.md 7.5). */
static void show(sstate_t s)
{
  switch (s)
  {
    case S_WAIT_CM7:    led_set(PAT_BOOT);  break;
    case S_IDLE:        led_set(outcome);   break;   /* READY, or the last result */
    case S_ARMED:       outcome = PAT_READY; led_set(PAT_ARMED); break;
    case S_PROC_WAIT:   led_set(PAT_BUSY);  break;
    case S_SHOW_RESULT:
      outcome = (SHARED_CTRL->decision == DEC_MATCH) ? PAT_MATCH : PAT_NOMATCH;
      led_set(outcome);
      break;
    case S_ERROR:       outcome = PAT_ERROR; led_set(PAT_ERROR); break;
  }
}

static void enter(sstate_t s)
{
  state = s;
  t_state = HAL_GetTick();
  show(s);
}

static int32_t in_state_ms(uint32_t now) { return (int32_t)(now - t_state); }

static const char *reason_text(uint8_t reason)
{
  switch (reason)
  {
    case BAD_HDR:     return "HDR";
    case BAD_CRC:     return "CRC";
    case BAD_TIMEOUT: return "TIMEOUT";
    default:          return "ERR";
  }
}

static int is_photo_frame(uint8_t t)
{
  return t == FT_PHOTO_START || t == FT_PHOTO_CHUNK || t == FT_PHOTO_END;
}

static void new_session(void);

void session_init(void)                                          /* row 1 */
{
  photo_rx_init();
  /* Session numbers start at 1: the M7 clears the mailbox (all result stamps 0)
     before it releases the M4, so 0 always means "no session" (DESIGN.md 7.10). */
  new_session();
  enter(S_WAIT_CM7);              /* READY is sent once the M7 is ready */
}

/* Start a new session number (DESIGN.md 7.10). Clear the slots FIRST, then
   change the number: the M7 must never see the new number together with the
   old session's slot bits (it would process old photos as new ones). */
static void new_session(void)
{
  SHARED_CTRL->slot_valid_mask = 0;
  __DMB();
  SHARED_CTRL->session_id++;
  __DMB();
}

static void arm(void)                                            /* row 4 */
{
  n = 0;
  SHARED_CTRL->status = JOB_NONE;
  new_session();
  photo_rx_reset();
  last_activity_ms = HAL_GetTick();
  serial_send_line("ARMED");
  enter(S_ARMED);
}

static void to_idle(const char *line)             /* cancel: retire the session */
{
  new_session();
  photo_rx_reset();
  if (line) serial_send_line(line);
  enter(S_IDLE);
}

static void to_error(const char *line)            /* error: retire the session */
{
  new_session();
  photo_rx_reset();
  serial_send_line(line);
  enter(S_ERROR);
}

static void on_button(void)
{
  switch (state)
  {
    case S_IDLE:        arm();                 break;   /* row 4  */
    case S_SHOW_RESULT: arm();                 break;   /* row 17 */
    case S_ARMED:       to_idle("CANCELLED");  break;   /* row 10 */
    case S_ERROR:       arm();                 break;   /* row 18b */
    default:                                   break;   /* WAIT_CM7, PROC_WAIT (row 15): ignored */
  }
}

static void on_frame(const event_t *ev)
{
  char line[48];

  if (ev->frame_type == FT_PING)
  {
    serial_send_line("PONG");
    return;
  }

  if (ev->frame_type == FT_CANCEL)
  {
    if (state == S_ARMED) to_idle("CANCELLED");                  /* row 10 */
    return;
  }

  if (is_photo_frame(ev->frame_type))
  {
    if (state == S_ARMED)                                        /* row 6 */
    {
      last_activity_ms = HAL_GetTick();
      led_activity();
      photo_rx_on_frame(ev, n);
    }
    else if (state == S_PROC_WAIT)                               /* row 14 */
    {
      snprintf(line, sizeof(line), "NAK %u - BUSY", (unsigned)ev->slot);
      serial_send_line(line);
    }
    else                                                         /* row 5 */
    {
      snprintf(line, sizeof(line), "NAK %u - NOT_ARMED", (unsigned)ev->slot);
      serial_send_line(line);
    }
    return;
  }

  if (ev->frame_type == FT_DUMP)
  {
    /* Debug read-back of a stored 160x120 slot (DESIGN.md 6.2):
       "DUMP <slot> 19200" then the 19200 raw pixel bytes, row by row. */
    if (SHARED_CTRL->slot_valid_mask & (1U << ev->slot))
    {
      snprintf(line, sizeof(line), "DUMP %u %u", (unsigned)ev->slot, (unsigned)FRAME_BYTES);
      serial_send_line(line);
      serial_send_bytes(FRAME_STORE->px[ev->slot], FRAME_BYTES);
    }
    else
    {
      snprintf(line, sizeof(line), "NAK %u - EMPTY", (unsigned)ev->slot);
      serial_send_line(line);
    }
  }
}

static void on_bad_frame(const event_t *ev)
{
  char line[48];

  if (ev->has_hdr)
  {
    snprintf(line, sizeof(line), "NAK %u %u %s",
             (unsigned)ev->slot, (unsigned)ev->seq, reason_text(ev->reason));
  }
  else
  {
    snprintf(line, sizeof(line), "NAK - - %s", reason_text(ev->reason));
  }
  serial_send_line(line);
}

static void on_photo_ok(const event_t *ev)                       /* rows 7, 9 */
{
  if (state != S_ARMED || ev->slot != n || n >= NUM_SLOTS) return;

  /* Publish slot n (DESIGN.md 7.10): its pixels are written (finalize), then
     the bit that says "ready", then the doorbell. */
  __DMB();
  SHARED_CTRL->slot_valid_mask |= (uint8_t)(1U << n);
  __DMB();
  if (HAL_HSEM_FastTake(HSEM_JOB) == HAL_OK)
  {
    HAL_HSEM_Release(HSEM_JOB, 0);     /* -> HSEM1 interrupt on the M7: "go and look" */
  }
  n++;

  if (n == NUM_SLOTS)                                            /* row 9 */
  {
    enter(S_PROC_WAIT);                /* the M7 has at most the last photo left */
  }
}

static void on_result(void)                                      /* rows 12, 13 */
{
  if (state != S_PROC_WAIT) return;
  if (SHARED_CTRL->result_sid != SHARED_CTRL->session_id) return;   /* an old session's */
  __DMB();                             /* the stamp first, then the data it vouches for */

  if (SHARED_CTRL->status == JOB_DONE)
  {
    char line[48];
    for (uint32_t i = 0; i < NUM_SLOTS; i++)      /* DESIGN.md 6.2 */
    {
      const volatile face_box_t *b = &SHARED_CTRL->box[i];
      if (b->found)
        snprintf(line, sizeof(line), "FACE %u %u %u %u %u %d", (unsigned)i,
                 (unsigned)b->x, (unsigned)b->y, (unsigned)b->w, (unsigned)b->h,
                 (int)SHARED_CTRL->score_q[i]);
      else
        snprintf(line, sizeof(line), "FACE %u NONE", (unsigned)i);
      serial_send_line(line);
    }
    for (uint32_t i = 0; i < NUM_SLOTS; i++)      /* M7 time per photo (DWT, 400 MHz) */
    {
      snprintf(line, sizeof(line), "TIME %u %lu %lu", (unsigned)i,
               (unsigned long)(SHARED_CTRL->detect_cycles[i] / 400U),
               (unsigned long)(SHARED_CTRL->classify_cycles[i] / 400U));
      serial_send_line(line);
    }
    snprintf(line, sizeof(line), "RESULT %s %u/6",
             SHARED_CTRL->decision == DEC_MATCH ? "MATCH" : "NO_MATCH",
             (unsigned)SHARED_CTRL->yes_votes);
    serial_send_line(line);
    enter(S_SHOW_RESULT);
  }
  else
  {
    to_error("ERR PROC");
  }
}

static void cm7_is_ready(void)                                   /* row 2 */
{
  if (state == S_WAIT_CM7 && SHARED_CTRL->cm7_ready == 1U)
  {
    serial_send_line("READY");
    enter(S_IDLE);
  }
}

void session_on_event(const event_t *ev)
{
  switch (ev->type)
  {
    case EV_CM7_READY:  cm7_is_ready();    break;
    case EV_RESULT:     on_result();       break;
    case EV_BTN:        on_button();       break;
    case EV_FRAME:      on_frame(ev);      break;
    case EV_FRAME_BAD:  on_bad_frame(ev);  break;
    case EV_PHOTO_OK:   on_photo_ok(ev);   break;
    case EV_PHOTO_FAIL: /* row 8 */        break;
    default:                               break;
  }
}

void session_tick(uint32_t now_ms)
{
  photo_rx_tick(now_ms);

  switch (state)
  {
    case S_WAIT_CM7:
      cm7_is_ready();   /* also checks the flag, in case the HSEM ring came early */
      if (state == S_WAIT_CM7 && in_state_ms(now_ms) > (int32_t)CM7_TIMEOUT_MS)
        to_error("ERR CM7");                                     /* row 3 */
      break;

    case S_ARMED:
      if ((int32_t)(now_ms - last_activity_ms) > (int32_t)ARMED_TIMEOUT_MS)
        to_error("ERR TIMEOUT");                                 /* row 11 */
      break;

    case S_PROC_WAIT:
      if (in_state_ms(now_ms) > (int32_t)PROC_TIMEOUT_MS)
        to_error("ERR PROC");                                    /* row 13 */
      break;

    case S_SHOW_RESULT:
      if (in_state_ms(now_ms) > (int32_t)SHOW_MS) enter(S_IDLE); /* row 16 */
      break;

    case S_ERROR:
      if (in_state_ms(now_ms) > (int32_t)ERROR_MS) enter(S_IDLE); /* row 18 */
      break;

    default:
      break;
  }
}
