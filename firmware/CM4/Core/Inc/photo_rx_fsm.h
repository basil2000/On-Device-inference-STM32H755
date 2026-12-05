/**
  ******************************************************************************
  * @file    photo_rx_fsm.h
  * @brief   FSM-3: receive one photo in chunks, decode it with the hardware
  *          JPEG codec and shrink it into its 160x120 slot (DESIGN.md 7.3).
  ******************************************************************************
  */
#ifndef PHOTO_RX_FSM_H
#define PHOTO_RX_FSM_H

#include <stdint.h>
#include "evq.h"

void photo_rx_init(void);

/* Abandon any photo in progress, silently (cancel / session timeout). */
void photo_rx_reset(void);

/* PHOTO_START / PHOTO_CHUNK / PHOTO_END frame while the session is ARMED.
   n = number of photos already stored (the slot expected next). */
void photo_rx_on_frame(const event_t *ev, uint8_t n);

/* EV_JPEG_NEED_DATA / INFO / DATA / DONE / ERR from the codec callbacks. */
void photo_rx_on_codec_event(const event_t *ev);

/* Call regularly with HAL_GetTick(): 10 s without data fails the photo. */
void photo_rx_tick(uint32_t now_ms);

#endif /* PHOTO_RX_FSM_H */
