/**
  ******************************************************************************
  * @file    evq.c
  * @brief   ISR-safe event ring queue (DESIGN.md section 7).
  *
  *          Many producers (several interrupt handlers + main), one consumer
  *          (main). A push can be interrupted by another interrupt that also
  *          pushes, so the push is done with interrupts briefly disabled.
  ******************************************************************************
  */
#include "evq.h"
#include "diag.h"
#include "stm32h7xx.h"      /* __get_PRIMASK, __disable_irq, __set_PRIMASK */

#define EVQ_SIZE 32U        /* must be a power of two */

static event_t           q[EVQ_SIZE];
static volatile uint32_t head;   /* next slot to write (producers) */
static volatile uint32_t tail;   /* next slot to read  (consumer)  */

bool evq_push(const event_t *ev)
{
  bool ok = false;

  /* Critical section: save the current interrupt-enable state, disable
     interrupts, and restore the saved state afterwards. Restoring (instead of
     blindly re-enabling) keeps this correct when called from an ISR or from
     code that already had interrupts disabled. */
  uint32_t primask = __get_PRIMASK();
  __disable_irq();

  if ((head - tail) < EVQ_SIZE)
  {
    q[head & (EVQ_SIZE - 1U)] = *ev;
    head++;
    ok = true;
  }
  else
  {
    g_diag.evq_overflows++;
  }

  __set_PRIMASK(primask);
  return ok;
}

bool evq_pop(event_t *ev)
{
  /* Only main() pops, so 'tail' has a single writer. 'head' is read once;
     an interrupt pushing at the same time only adds after it. */
  if (tail == head)
  {
    return false;
  }
  *ev = q[tail & (EVQ_SIZE - 1U)];
  tail++;
  return true;
}
