/**
  ******************************************************************************
  * @file    led_fsm.h
  * @brief   FSM-5: LED indicator (DESIGN.md 7.5). The session controller picks
  *          a pattern for its state; led_tick() runs it without blocking.
  ******************************************************************************
  */
#ifndef LED_FSM_H
#define LED_FSM_H

#include <stdint.h>

typedef enum {
  PAT_BOOT,       /* all off              : starting, waiting for the M7       */
  PAT_READY,      /* green on             : ready, no result yet               */
  PAT_ARMED,      /* yellow on, flicker   : receiving photos                   */
  PAT_BUSY,       /* yellow 4 Hz          : the M7 is processing               */
  PAT_MATCH,      /* green 2 Hz           : it is you                          */
  PAT_NOMATCH,    /* red 2 Hz             : it is not you                      */
  PAT_ERROR       /* red on               : something went wrong               */
} led_pattern_t;

void led_init(void);
void led_set(led_pattern_t p);      /* restarts the pattern from its on-phase */
void led_activity(void);            /* ARMED: brief yellow flicker per chunk  */
void led_tick(uint32_t now_ms);

#endif /* LED_FSM_H */
