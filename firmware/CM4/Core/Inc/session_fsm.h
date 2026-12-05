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

/* Handles EV_BTN, EV_FRAME and EV_FRAME_BAD. */
void session_on_event(const event_t *ev);

#endif /* SESSION_FSM_H */
