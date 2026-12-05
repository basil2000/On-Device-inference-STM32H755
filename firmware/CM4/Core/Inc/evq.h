/**
  ******************************************************************************
  * @file    evq.h
  * @brief   Event queue for the Cortex-M4 (DESIGN.md section 7).
  *
  *          Interrupt handlers only push small events here; main() pops them
  *          one at a time and hands them to the state machines
  *          ("ISRs -> event queue -> dispatcher -> FSMs").
  ******************************************************************************
  */
#ifndef EVQ_H
#define EVQ_H

#include <stdint.h>
#include <stdbool.h>

typedef enum {
  EV_NONE = 0,
  EV_BTN_EDGE,      /* EXTI13 rising edge (raw, may bounce)        - from ISR  */
  EV_BTN,           /* one clean button press (after debounce)     - FSM-4     */
  EV_CM7_READY,     /* M7 released HSEM_CM7_READY (boot finished)  - from ISR  */
  EV_RESULT,        /* M7 released HSEM_RESULT (job finished)      - from ISR  */
  EV_UART_ERR,      /* USART3 error stopped the DMA reception      - from ISR  */
  EV_FRAME,         /* valid frame received (CRC OK)               - FSM-2     */
  EV_FRAME_BAD,     /* frame rejected                              - FSM-2     */
  EV_PHOTO_OK,      /* photo in .slot fully received, file CRC OK  - FSM-3     */
  EV_PHOTO_FAIL,    /* photo in .slot failed (NAK already sent)    - FSM-3     */
  /* JPEG codec callbacks (ISR). .seq = decode generation, so events from an
     aborted decode are ignored. */
  EV_JPEG_NEED_DATA,/* a chunk buffer became free                  - from ISR  */
  EV_JPEG_INFO,     /* header read: size, colour format            - from ISR  */
  EV_JPEG_DATA,     /* output buffer .slot full, .len bytes        - from ISR  */
  EV_JPEG_DONE,     /* whole image decoded                         - from ISR  */
  EV_JPEG_ERR,      /* decode error                                - from ISR  */
} ev_type_t;

/* Reasons carried by EV_FRAME_BAD (become the <reason> of a NAK line). */
typedef enum {
  BAD_HDR = 1,
  BAD_CRC,
  BAD_TIMEOUT,
} bad_reason_t;

typedef struct {
  uint8_t        type;      /* ev_type_t */
  uint8_t        frame_type;/* EV_FRAME / EV_FRAME_BAD: protocol TYPE byte   */
  uint8_t        slot;      /* EV_FRAME / EV_FRAME_BAD                        */
  uint8_t        reason;    /* EV_FRAME_BAD: bad_reason_t                     */
  uint8_t        has_hdr;   /* EV_FRAME_BAD: 1 if slot/seq are known          */
  uint16_t       seq;       /* EV_FRAME / EV_FRAME_BAD                        */
  uint16_t       len;       /* EV_FRAME: payload length                       */
  const uint8_t *data;      /* EV_FRAME: payload (valid until the next frame) */
} event_t;

/* Push from any context (interrupt or main). Returns false if the queue is
   full; the event is then dropped and counted in g_diag.evq_overflows. */
bool evq_push(const event_t *ev);

/* Pop from main() only. Returns false if the queue is empty. */
bool evq_pop(event_t *ev);

/* Convenience for events that carry only a type. */
static inline bool evq_push_type(ev_type_t type)
{
  event_t ev = {0};
  ev.type = (uint8_t)type;
  return evq_push(&ev);
}

#endif /* EVQ_H */
