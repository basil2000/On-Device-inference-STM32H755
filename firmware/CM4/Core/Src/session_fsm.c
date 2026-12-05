/**
  ******************************************************************************
  * @file    session_fsm.c
  * @brief   FSM-1: session controller (DESIGN.md 7.1).
  *
  *  Implemented now (rows of the DESIGN.md 7.1 table):
  *    boot             -> send READY, IDLE  (WAIT_CM7 comes with the M7 job controller)
  *    #4  IDLE  EV_BTN -> n = 0, slot_valid_mask = 0, job_id++, send ARMED, ARMED
  *    #5  IDLE  PHOTO_* frame -> send "NAK <slot> - NOT_ARMED"
  *    #6  ARMED PHOTO_* frame -> FSM-3, reset the inactivity timer
  *    #7  ARMED EV_PHOTO_OK   -> set slot bit, n++
  *    #8  ARMED EV_PHOTO_FAIL -> nothing (FSM-3 already sent the NAK)
  *    #10 ARMED EV_BTN or CANCEL -> FSM-3 abort, send CANCELLED, IDLE
  *    #11 ARMED 60 s without photo frames -> send ERR TIMEOUT, IDLE
  *        (DESIGN.md goes through ERROR for 3 s; added with the result display)
  *    any state PING   -> send PONG
  *    bad frame        -> send "NAK <slot|-> <seq|-> <HDR|CRC|TIMEOUT>"
 *    any state DUMP   -> "DUMP <slot> 19200" + pixels, or "NAK <slot> - EMPTY"
  *  After the 6th photo (n == 6) the session stays ARMED for now; handing the
  *  job to the M7 (#9, PROC_WAIT) comes with the M7 job controller.
  ******************************************************************************
  */
#include "session_fsm.h"
#include "serial.h"
#include "parser_fsm.h"
#include "photo_rx_fsm.h"
#include "main.h"           /* HAL_GetTick */
#include "../../../Common/Inc/shared.h"
#include <stdio.h>

#define ARMED_TIMEOUT_MS 60000U   /* DESIGN.md 7.1 row 11 */

typedef enum { S_IDLE, S_ARMED } sstate_t;

static sstate_t state;
static uint8_t  n;               /* photos stored in this session (0..6) */
static uint32_t last_activity_ms;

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

static void go_idle(const char *line)
{
  photo_rx_reset();
  serial_send_line(line);
  state = S_IDLE;
}

void session_init(void)
{
  state = S_IDLE;
  photo_rx_init();
  serial_send_line("READY");
}

static void on_button(void)
{
  if (state == S_IDLE)                                             /* row 4 */
  {
    n = 0;
    SHARED_CTRL->slot_valid_mask = 0;   /* clear the 6 photo slots */
    SHARED_CTRL->job_id++;
    photo_rx_reset();
    last_activity_ms = HAL_GetTick();
    serial_send_line("ARMED");
    state = S_ARMED;
  }
  else /* S_ARMED */                                               /* row 10 */
  {
    go_idle("CANCELLED");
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
    if (state == S_ARMED) go_idle("CANCELLED");                    /* row 10 */
    return;
  }

  if (is_photo_frame(ev->frame_type))
  {
    if (state == S_IDLE)                                           /* row 5 */
    {
      snprintf(line, sizeof(line), "NAK %u - NOT_ARMED", (unsigned)ev->slot);
      serial_send_line(line);
    }
    else                                                           /* row 6 */
    {
      last_activity_ms = HAL_GetTick();
      photo_rx_on_frame(ev, n);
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

static void on_photo_ok(const event_t *ev)                         /* row 7 */
{
  if (state == S_ARMED && ev->slot == n && n < NUM_SLOTS)
  {
    SHARED_CTRL->slot_valid_mask |= (uint8_t)(1U << n);
    n++;
  }
}

void session_on_event(const event_t *ev)
{
  switch (ev->type)
  {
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

  if (state == S_ARMED &&
      (int32_t)(now_ms - last_activity_ms) > (int32_t)ARMED_TIMEOUT_MS) /* row 11 */
  {
    go_idle("ERR TIMEOUT");
  }
}
