/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "crc.h"
#include "dma.h"
#include "jpeg.h"
#include "usart.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "../../../Common/Inc/shared.h"   /* firmware/Common/Inc/shared.h */
#include "evq.h"
#include "diag.h"
#include "serial.h"
#include "crc32.h"
#include "parser_fsm.h"
#include "button_fsm.h"
#include "session_fsm.h"
#include "photo_rx_fsm.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* DUAL_CORE_BOOT_SYNC_SEQUENCE: Define for dual core boot synchronization    */
/*                             demonstration code based on hardware semaphore */
/* This define is present in both CM7/CM4 projects                            */
/* To comment when developping/debugging on a single core                     */
#define DUAL_CORE_BOOT_SYNC_SEQUENCE

#if defined(DUAL_CORE_BOOT_SYNC_SEQUENCE)
#ifndef HSEM_ID_0
#define HSEM_ID_0 (0U) /* HW semaphore 0*/
#endif
#endif /* DUAL_CORE_BOOT_SYNC_SEQUENCE */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */
/* Diagnostic counters (diag.h); read them with the debugger. */
volatile diag_t g_diag;
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
/* HSEM ping-pong with the M7: toggle yellow, count a pong, ring the M7 back. */
static void on_hsem_ping(void)
{
  HAL_GPIO_TogglePin(LED_YELLOW_GPIO_Port, LED_YELLOW_Pin);

  SHARED_CTRL->pong_count++;
  __DMB();   /* the count must be in memory before the M7 is interrupted */

  if (HAL_HSEM_FastTake(HSEM_JOB) == HAL_OK)
  {
    HAL_HSEM_Release(HSEM_JOB, 0);   /* release -> HSEM1 interrupt on the M7 */
  }
}

/* Dispatcher: hand one event to whoever handles it (DESIGN.md 7). */
static void dispatch(const event_t *ev)
{
  switch (ev->type)
  {
    case EV_BTN_EDGE:  button_on_edge(HAL_GetTick()); break;
    case EV_HSEM_PING: on_hsem_ping();                break;
    case EV_UART_ERR:  serial_restart();              break;
    case EV_BTN:
    case EV_FRAME:
    case EV_FRAME_BAD:
    case EV_PHOTO_OK:
    case EV_PHOTO_FAIL: session_on_event(ev);         break;
    case EV_JPEG_NEED_DATA:
    case EV_JPEG_INFO:
    case EV_JPEG_DATA:
    case EV_JPEG_DONE:
    case EV_JPEG_ERR:  photo_rx_on_codec_event(ev);   break;
    default:                                          break;
  }
}
/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

/* USER CODE BEGIN Boot_Mode_Sequence_1 */
#if defined(DUAL_CORE_BOOT_SYNC_SEQUENCE)
  /*HW semaphore Clock enable*/
  __HAL_RCC_HSEM_CLK_ENABLE();
  /* Activate HSEM notification for Cortex-M4*/
  HAL_HSEM_ActivateNotification(__HAL_HSEM_SEMID_TO_MASK(HSEM_ID_0));
  /*
  Domain D2 goes to STOP mode (Cortex-M4 in deep-sleep) waiting for Cortex-M7 to
  perform system initialization (system clock config, external memory configuration.. )
  */
  HAL_PWREx_ClearPendingEvent();
  HAL_PWREx_EnterSTOPMode(PWR_MAINREGULATOR_ON, PWR_STOPENTRY_WFE, PWR_D2_DOMAIN);
  /* Clear HSEM flag */
  __HAL_HSEM_CLEAR_FLAG(__HAL_HSEM_SEMID_TO_MASK(HSEM_ID_0));

#endif /* DUAL_CORE_BOOT_SYNC_SEQUENCE */
/* USER CODE END Boot_Mode_Sequence_1 */
  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_DMA_Init();
  MX_USART3_UART_Init();
  MX_CRC_Init();
  MX_JPEG_Init();
  /* USER CODE BEGIN 2 */
  /* Ask the HSEM block to interrupt the M4 whenever the M7 releases
     HSEM_RESULT (the "ping"). */
  __HAL_HSEM_CLEAR_FLAG(__HAL_HSEM_SEMID_TO_MASK(HSEM_RESULT));
  HAL_HSEM_ActivateNotification(__HAL_HSEM_SEMID_TO_MASK(HSEM_RESULT));

  g_diag.crc_selftest      = crc32_selftest();            /* expect 0xCBF43926 */
  g_diag.crc_selftest_cont = crc32_selftest_continue();   /* expect 0xCBF43926 */

  parser_init();
  button_init();
  serial_init();      /* start circular DMA reception from the Mac */
  session_init();     /* sends READY */

  uint32_t last_heartbeat = HAL_GetTick();
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
    uint32_t now = HAL_GetTick();

    /* 1) New bytes from the Mac -> frame parser (may emit frame events). */
    serial_poll(parser_feed);

    /* 2) Time-based checks: frame gap timeout, button debounce,
          photo gap (10 s) and session inactivity (60 s) timeouts. */
    parser_tick(now);
    button_tick(now);
    session_tick(now);

    /* 3) Handle every queued event, one at a time (run-to-completion). */
    event_t ev;
    while (evq_pop(&ev))
    {
      dispatch(&ev);
    }

    /* 4) Heartbeat: green LED toggles every 500 ms without blocking. */
    if (now - last_heartbeat >= 500U)
    {
      last_heartbeat += 500U;
      HAL_GPIO_TogglePin(LED_GREEN_GPIO_Port, LED_GREEN_Pin);
    }
  }
  /* USER CODE END 3 */
}

/* USER CODE BEGIN 4 */
/**
  * @brief  Called by HAL_HSEM_IRQHandler (from HSEM2_IRQHandler) when a
  *         semaphore this core asked to be notified about is released.
  *         Kept short: it only queues an event for the main loop.
  * @param  SemMask bit n set = semaphore n was released
  */
void HAL_HSEM_FreeCallback(uint32_t SemMask)
{
  if (SemMask & __HAL_HSEM_SEMID_TO_MASK(HSEM_RESULT))
  {
    (void)evq_push_type(EV_HSEM_PING);

    /* HAL_HSEM_IRQHandler switched this notification off; switch it back on
       so the next ping also interrupts us. */
    HAL_HSEM_ActivateNotification(__HAL_HSEM_SEMID_TO_MASK(HSEM_RESULT));
  }
}
/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
