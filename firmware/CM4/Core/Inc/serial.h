/**
  ******************************************************************************
  * @file    serial.h
  * @brief   USART3 link to the Mac: circular DMA receive ring + line output.
  ******************************************************************************
  */
#ifndef SERIAL_H
#define SERIAL_H

#include <stdint.h>

/* UART DMA ring. Stop-and-wait means at most one frame (<= 4108 bytes) is in
   flight, plus a possible resend after a 1 s timeout. 16 KB holds ~3 whole
   frames, so the ring cannot overflow however long the main loop is held up
   (e.g. by the JPEG codec interrupt). A 2 KB ring did overflow: it covers only
   22 ms at 921600 baud. (DESIGN.md 5.2) */
#define SERIAL_RX_RING_SIZE 16384U

/* Start circular DMA reception into the ring. Call once after MX_USART3_UART_Init(). */
void serial_init(void);

/* Restart reception after a USART3 error (EV_UART_ERR). main() context only. */
void serial_restart(void);

/* Pass every byte that arrived since the last call to byte_sink(). main() context only. */
void serial_poll(void (*byte_sink)(uint8_t byte));

/* Send one text line; '\n' is added. Blocking, main() context only. */
void serial_send_line(const char *text);

/* Send raw bytes (e.g. a 19200-byte image for DUMP). Blocking, main() only. */
void serial_send_bytes(const uint8_t *data, uint16_t len);

#endif /* SERIAL_H */
