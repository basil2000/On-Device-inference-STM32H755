/**
  ******************************************************************************
  * @file    session_fsm.h
  * @brief   FSM-1: session controller on the Cortex-M4 (DESIGN.md 7.1).
  ******************************************************************************
  */
#ifndef SESSION_FSM_H
#define SESSION_FSM_H

#include "evq.h"

/* Sends READY and enters IDLE. */
void session_init(void);

/* Handles EV_BTN, EV_FRAME, EV_FRAME_BAD, EV_PHOTO_OK and EV_PHOTO_FAIL. */
void session_on_event(const event_t *ev);

/* Call regularly with HAL_GetTick(): photo gap and session timeouts. */
void session_tick(uint32_t now_ms);

#endif /* SESSION_FSM_H */
