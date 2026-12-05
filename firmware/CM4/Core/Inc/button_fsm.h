/**
  ******************************************************************************
  * @file    button_fsm.h
  * @brief   FSM-4: user button (B1, PC13, active high) debouncer (DESIGN.md 7.4).
  ******************************************************************************
  */
#ifndef BUTTON_FSM_H
#define BUTTON_FSM_H

#include <stdint.h>

void button_init(void);

/* EV_BTN_EDGE from the EXTI13 interrupt. */
void button_on_edge(uint32_t now_ms);

/* Call regularly with HAL_GetTick(). Emits EV_BTN once per clean press. */
void button_tick(uint32_t now_ms);

#endif /* BUTTON_FSM_H */
