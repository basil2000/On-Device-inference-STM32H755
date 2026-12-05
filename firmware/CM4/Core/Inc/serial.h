/**
  ******************************************************************************
  * @file    serial.h
  * @brief   USART3 link to the Mac: circular DMA receive ring + line output.
  ******************************************************************************
  */
#ifndef SERIAL_H
#define SERIAL_H

#include <stdint.h>

#define SERIAL_RX_RING_SIZE 2048U   /* DESIGN.md 5.2: 2 KB UART DMA ring */

/* Start circular DMA reception into the ring. Call once after MX_USART3_UART_Init(). */
void serial_init(void);

/* Restart reception after a USART3 error (EV_UART_ERR). main() context only. */
void serial_restart(void);

/* Pass every byte that arrived since the last call to byte_sink(). main() context only. */
void serial_poll(void (*byte_sink)(uint8_t byte));

/* Send one text line; '\n' is added. Blocking, main() context only. */
void serial_send_line(const char *text);

#endif /* SERIAL_H */
