/**
  ******************************************************************************
  * @file    diag.h
  * @brief   Diagnostic counters for the Cortex-M4. Read them with the debugger
  *          (symbol g_diag) to see what the serial link is doing.
  ******************************************************************************
  */
#ifndef DIAG_H
#define DIAG_H

#include <stdint.h>

typedef struct {
  uint32_t crc_selftest;    /* CRC of "123456789" at boot; must be 0xCBF43926 */
  uint32_t rx_bytes;        /* bytes taken from the DMA ring                  */
  uint32_t uart_errors;     /* USART3 errors (each one restarts reception)    */
  uint32_t frames_ok;       /* frames with a correct CRC                      */
  uint32_t frames_bad_hdr;  /* frames with an invalid header                  */
  uint32_t frames_bad_crc;  /* frames with a CRC mismatch                     */
  uint32_t frames_timeout;  /* frames abandoned after a 100 ms gap            */
  uint32_t evq_overflows;   /* events dropped because the queue was full      */
  uint32_t btn_presses;     /* debounced button presses                       */
  uint32_t tx_errors;       /* failed UART transmissions                      */
  /* photo transfer (FSM-3) */
  uint32_t crc_selftest_cont; /* "12345" continued with "6789"; 0xCBF43926    */
  uint32_t chunks_ok;       /* chunks accepted in order                       */
  uint32_t chunks_dup;      /* duplicate chunks (OK resent, not counted)      */
  uint32_t chunks_nak;      /* chunks rejected with NAK SEQ                   */
  uint32_t photos_ok;       /* photos whose whole-file CRC matched            */
  uint32_t photos_failed;   /* photos ended with NAK FILECRC / TIMEOUT / ...  */
  /* JPEG decode + shrink */
  uint32_t jpeg_errors;     /* decoder error callbacks                        */
  uint32_t ok_deferred;     /* OKs held back until a chunk buffer was free    */
  uint32_t out_pauses;      /* decoder output paused (both buffers full)      */
  uint32_t last_photo_ms;   /* PHOTO_START -> ACK of the last photo           */
  uint32_t last_tail_ms;    /* END received -> ACK (decode + shrink finish)   */
} diag_t;

extern volatile diag_t g_diag;

#endif /* DIAG_H */
