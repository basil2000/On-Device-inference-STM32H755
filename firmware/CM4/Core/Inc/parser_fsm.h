/**
  ******************************************************************************
  * @file    parser_fsm.h
  * @brief   FSM-2: byte-level frame parser for Mac -> board frames
  *          (DESIGN.md 6.1 and 7.2).
  ******************************************************************************
  */
#ifndef PARSER_FSM_H
#define PARSER_FSM_H

#include <stdint.h>

/* Frame TYPE values (DESIGN.md 6.1) */
#define FT_PHOTO_START 0x01U
#define FT_PHOTO_CHUNK 0x02U
#define FT_PHOTO_END   0x03U
#define FT_CANCEL      0x04U
#define FT_PING        0x05U
#define FT_DUMP        0x06U

void parser_init(void);

/* Feed one received byte. Emits EV_FRAME / EV_FRAME_BAD into the event queue. */
void parser_feed(uint8_t byte);

/* Call regularly with HAL_GetTick(): abandons a frame after a 100 ms gap. */
void parser_tick(uint32_t now_ms);

#endif /* PARSER_FSM_H */
