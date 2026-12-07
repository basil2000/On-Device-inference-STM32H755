/**
  ******************************************************************************
  * @file    led_fsm.c
  * @brief   FSM-5: LED indicator (DESIGN.md 7.5).
  *
  *  Two phases, ON and OFF. Each pattern says which LEDs are lit in each phase
  *  and how long the phase lasts; a steady pattern has no OFF phase.
  *
  *    LED_ON_PHASE  --t >= on_ms  / write OFF mask--> LED_OFF_PHASE
  *    LED_OFF_PHASE --t >= off_ms / write ON mask --> LED_ON_PHASE
  *    any phase     --led_set(new pattern)        --> LED_ON_PHASE, t = 0
  *
  *  The session controller chooses the pattern. MATCH, NO_MATCH and ERROR
  *  stay until the next blue-button press, also after the session itself
  *  has gone back to IDLE (session_fsm.c, show()). All three LEDs belong to
  *  the M4 (one owner per pin).
  ******************************************************************************
  */
#include "led_fsm.h"
#include "main.h"

#define G  0x1U      /* green  LD1, PB0  */
#define Y  0x2U      /* yellow LD2, PE1  */
#define R  0x4U      /* red    LD3, PB14 */

#define FLICKER_MS 40U   /* yellow off this long when a chunk arrives (ARMED) */

typedef struct { uint8_t on_mask, off_mask; uint16_t on_ms, off_ms; } pattern_t;

static const pattern_t patterns[] = {
  [PAT_BOOT]    = { 0, 0, 1000,   0 },   /* off    */
  [PAT_READY]   = { G, G, 1000,   0 },   /* steady */
  [PAT_ARMED]   = { Y, Y, 1000,   0 },   /* steady (+ flicker) */
  [PAT_BUSY]    = { Y, 0,  125, 125 },   /* 4 Hz   */
  [PAT_MATCH]   = { G, 0,  250, 250 },   /* 2 Hz   */
  [PAT_NOMATCH] = { R, 0,  250, 250 },   /* 2 Hz   */
  [PAT_ERROR]   = { R, R, 1000,   0 },   /* steady */
};

static led_pattern_t cur = PAT_BOOT;
static uint8_t  on_phase;
static uint32_t t_phase;
static uint8_t  need_init;          /* (re)start the pattern at the next tick */
static uint32_t flicker_until;
static uint8_t  flickering;

static void write(uint8_t mask)
{
  HAL_GPIO_WritePin(LED_GREEN_GPIO_Port,  LED_GREEN_Pin,  (mask & G) ? GPIO_PIN_SET : GPIO_PIN_RESET);
  HAL_GPIO_WritePin(LED_YELLOW_GPIO_Port, LED_YELLOW_Pin, (mask & Y) ? GPIO_PIN_SET : GPIO_PIN_RESET);
  HAL_GPIO_WritePin(LED_RED_GPIO_Port,    LED_RED_Pin,    (mask & R) ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

void led_init(void)
{
  cur = PAT_BOOT;
  need_init = 1;
}

void led_set(led_pattern_t p)
{
  if (p == cur && !need_init) return;   /* same pattern: keep its rhythm */
  cur = p;
  need_init = 1;
  flickering = 0;
}

void led_activity(void)
{
  if (cur != PAT_ARMED) return;
  flickering = 1;
  flicker_until = HAL_GetTick() + FLICKER_MS;
}

void led_tick(uint32_t now_ms)
{
  const pattern_t *p = &patterns[cur];

  if (need_init)
  {
    need_init = 0;
    on_phase = 1;
    t_phase = now_ms;
    write(p->on_mask);
    return;
  }

  if (flickering)
  {
    if ((int32_t)(now_ms - flicker_until) >= 0) { flickering = 0; write(p->on_mask); }
    else write(p->on_mask & (uint8_t)~Y);
    return;
  }

  if (p->off_ms == 0) return;            /* steady pattern */

  uint32_t dt = now_ms - t_phase;
  if (on_phase && dt >= p->on_ms)
  {
    on_phase = 0;
    t_phase += p->on_ms;
    write(p->off_mask);
  }
  else if (!on_phase && dt >= p->off_ms)
  {
    on_phase = 1;
    t_phase += p->off_ms;
    write(p->on_mask);
  }
}
