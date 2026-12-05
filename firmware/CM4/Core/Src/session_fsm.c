/**
  ******************************************************************************
  * @file    session_fsm.c
  * @brief   FSM-1: session controller (DESIGN.md 7.1), serial-link subset.
  *
  *  Implemented now (rows of the DESIGN.md 7.1 table):
  *    boot             -> send READY, IDLE  (WAIT_CM7 comes with the M7 job controller)
  *    #4  IDLE  EV_BTN -> slot_valid_mask = 0, job_id++, send ARMED, ARMED
  *    #5  IDLE  PHOTO_* frame -> send "NAK <slot> - NOT_ARMED"
  *    #10 ARMED EV_BTN or CANCEL -> send CANCELLED, IDLE
  *    any state PING   -> send PONG
  *    bad frame        -> send "NAK <slot|-> <seq|-> <HDR|CRC|TIMEOUT>"
  *  Later steps add photo reception (#6-#9), processing and results.
  ******************************************************************************
  */
#include "session_fsm.h"
#include "serial.h"
#include "parser_fsm.h"
#include "../../../Common/Inc/shared.h"
#include <stdio.h>

typedef enum { S_IDLE, S_ARMED } sstate_t;

static sstate_t state;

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

void session_init(void)
{
  state = S_IDLE;
  serial_send_line("READY");
}

static void on_button(void)
{
  if (state == S_IDLE)
  {
    SHARED_CTRL->slot_valid_mask = 0;   /* clear the 6 photo slots */
    SHARED_CTRL->job_id++;
    serial_send_line("ARMED");
    state = S_ARMED;
  }
  else /* S_ARMED */
  {
    serial_send_line("CANCELLED");
    state = S_IDLE;
  }
}

static void on_frame(const event_t *ev)
{
  char line[48];

  switch (ev->frame_type)
  {
    case FT_PING:
      serial_send_line("PONG");
      break;

    case FT_CANCEL:
      if (state == S_ARMED)
      {
        serial_send_line("CANCELLED");
        state = S_IDLE;
      }
      break;

    default:
      if (is_photo_frame(ev->frame_type) && state == S_IDLE)
      {
        snprintf(line, sizeof(line), "NAK %u - NOT_ARMED", (unsigned)ev->slot);
        serial_send_line(line);
      }
      /* ARMED + photo frames, and DUMP: added in the photo transfer step. */
      break;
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

void session_on_event(const event_t *ev)
{
  switch (ev->type)
  {
    case EV_BTN:       on_button();       break;
    case EV_FRAME:     on_frame(ev);      break;
    case EV_FRAME_BAD: on_bad_frame(ev);  break;
    default:                              break;
  }
}
