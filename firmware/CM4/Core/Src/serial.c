/**
  ******************************************************************************
  * @file    serial.c
  * @brief   USART3 link to the Mac (921600 8N1 over the ST-LINK USB cable).
  *
  *  Receive: DMA1 Stream 0 copies every incoming byte into rx_ring in circular
  *  mode, without the CPU. The DMA's NDTR register counts down from the ring
  *  size, so the DMA's write position is (SIZE - NDTR). serial_poll() reads
  *  from rd_idx up to that position.
  *
  *  Errors: on any USART3 error during DMA reception, the HAL stops the DMA
  *  (stm32h7xx_hal_uart.c, "Blocking error"). The error callback only pushes
  *  EV_UART_ERR; main() then calls serial_restart(), so the ring indexes are
  *  only ever touched from main().
  ******************************************************************************
  */
#include "serial.h"
#include "usart.h"
#include "evq.h"
#include "diag.h"
#include <string.h>

static uint8_t  rx_ring[SERIAL_RX_RING_SIZE];
static uint32_t rd_idx;   /* next byte to read; main() only */

static void start_rx(void)
{
  rd_idx = 0;   /* a (re)started DMA writes from the beginning of the ring */

  /* Clear any error flags left from before (e.g. bytes that arrived before
     reception was started), so the restart does not fail immediately. */
  __HAL_UART_CLEAR_FLAG(&huart3, UART_CLEAR_OREF | UART_CLEAR_NEF |
                                 UART_CLEAR_FEF  | UART_CLEAR_PEF);

  if (HAL_UART_Receive_DMA(&huart3, rx_ring, SERIAL_RX_RING_SIZE) != HAL_OK)
  {
    g_diag.uart_errors++;
  }
}

void serial_init(void)
{
  start_rx();
}

void serial_restart(void)
{
  HAL_UART_AbortReceive(&huart3);   /* make sure the HAL receive state is idle */
  start_rx();
}

void serial_poll(void (*byte_sink)(uint8_t byte))
{
  /* Where the DMA will write next. Right at a wrap-around NDTR can briefly
     read as SIZE (or 0), which both mean "position 0". */
  uint32_t wr = SERIAL_RX_RING_SIZE - __HAL_DMA_GET_COUNTER(huart3.hdmarx);
  if (wr >= SERIAL_RX_RING_SIZE)
  {
    wr = 0;
  }

  while (rd_idx != wr)
  {
    byte_sink(rx_ring[rd_idx]);
    rd_idx = (rd_idx + 1U) % SERIAL_RX_RING_SIZE;
    g_diag.rx_bytes++;
  }
}

void serial_send_line(const char *text)
{
  size_t n = strlen(text);
  if (HAL_UART_Transmit(&huart3, (const uint8_t *)text, (uint16_t)n, 50) != HAL_OK ||
      HAL_UART_Transmit(&huart3, (const uint8_t *)"\n", 1, 50) != HAL_OK)
  {
    g_diag.tx_errors++;
  }
}

void serial_send_bytes(const uint8_t *data, uint16_t len)
{
  /* ~11 us per byte at 921600 baud: allow twice the time it should take. */
  uint32_t timeout_ms = 20U + ((uint32_t)len * 22U) / 1000U;
  if (HAL_UART_Transmit(&huart3, data, len, timeout_ms) != HAL_OK)
  {
    g_diag.tx_errors++;
  }
}

/* HAL callback: runs in interrupt context after the HAL has stopped the DMA. */
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
  if (huart->Instance == USART3)
  {
    g_diag.uart_errors++;
    (void)evq_push_type(EV_UART_ERR);
  }
}
