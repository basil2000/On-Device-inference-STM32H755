/**
  ******************************************************************************
  * @file    button_fsm.c
  * @brief   FSM-4: button debouncer (DESIGN.md 7.4).
  *
  *  A mechanical button "bounces": one press gives several quick edges.
  *    RELEASED --rising edge--> DEBOUNCE (t0 = now)
  *    DEBOUNCE --30 ms, pin high--> PRESSED (emit EV_BTN)
  *    DEBOUNCE --30 ms, pin low --> RELEASED (it was a bounce / glitch)
  *    PRESSED  --pin low for 30 ms--> RELEASED
  ******************************************************************************
  */
#include "button_fsm.h"
#include "evq.h"
#include "diag.h"
#include "main.h"     /* USER_BTN_GPIO_Port, USER_BTN_Pin, HAL_GPIO_ReadPin */

#define DEBOUNCE_MS 30U

typedef enum { B_RELEASED, B_DEBOUNCE, B_PRESSED } bstate_t;

static bstate_t state;
static uint32_t t0;          /* DEBOUNCE: time of the first edge          */
static uint32_t low_since;   /* PRESSED: when the pin was first seen low  */
static uint8_t  low_seen;

static int pin_high(void)
{
  return HAL_GPIO_ReadPin(USER_BTN_GPIO_Port, USER_BTN_Pin) == GPIO_PIN_SET;
}

void button_init(void)
{
  state = B_RELEASED;
}

void button_on_edge(uint32_t now_ms)
{
  if (state == B_RELEASED)
  {
    state = B_DEBOUNCE;
    t0 = now_ms;
  }
  /* Edges in DEBOUNCE or PRESSED are bounces: ignore them. */
}

void button_tick(uint32_t now_ms)
{
  switch (state)
  {
    case B_RELEASED:
      break;

    case B_DEBOUNCE:
      /* Signed difference: t0 may be newer than now_ms (see parser_tick). */
      if ((int32_t)(now_ms - t0) >= (int32_t)DEBOUNCE_MS)
      {
        if (pin_high())
        {
          state = B_PRESSED;
          low_seen = 0;
          g_diag.btn_presses++;
          (void)evq_push_type(EV_BTN);
        }
        else
        {
          state = B_RELEASED;
        }
      }
      break;

    case B_PRESSED:
      if (pin_high())
      {
        low_seen = 0;                       /* still held (or bounced back) */
      }
      else if (!low_seen)
      {
        low_seen = 1;
        low_since = now_ms;
      }
      else if ((int32_t)(now_ms - low_since) >= (int32_t)DEBOUNCE_MS)
      {
        state = B_RELEASED;                 /* released for 30 ms */
      }
      break;
  }
}

/* HAL callback from EXTI15_10_IRQHandler: interrupt context, keep it short. */
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
  if (GPIO_Pin == USER_BTN_Pin)
  {
    (void)evq_push_type(EV_BTN_EDGE);
  }
}
