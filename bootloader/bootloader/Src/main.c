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

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "bootloader.h"
#include "serial_modem.h"
#include <stdio.h>
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

typedef enum {
  APP_TIMER,
  APP_SERIAL_MODEM_SENDING_COMMAND,
  APP_SERIAL_MODEM_RECEIVING_RESPONSE,
  APP_LENOVO_SENDING_MESSAGE
} AppState;

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
UART_HandleTypeDef huart2;
UART_HandleTypeDef huart3;

/* USER CODE BEGIN PV */

UART_HandleTypeDef *lenovo_uart_handle = &huart2;
UART_HandleTypeDef *serial_modem_uart_handle = &huart3;

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_USART2_UART_Init(void);
static void MX_USART3_UART_Init(void);
/* USER CODE BEGIN PFP */

static bool parse_response_status(const uint8_t *data, const uint16_t length, SerialModemResponseStatus *response_status) {
    const char *heystack = (char *)data;

    SerialModemResponseStatus tmp_status;

    if(strstr(heystack, "OK\r\n") != NULL) {
        tmp_status = SERIAL_MODEM_RESPONSE_OK;
    } else if(strstr(heystack, "ERROR\r\n") != NULL) {
        tmp_status = SERIAL_MODEM_RESPONSE_ERROR;
    } else {
        tmp_status = SERIAL_MODEM_RESPONSE_PENDING;
    }

    if(response_status != NULL) {
      *response_status = tmp_status;
    }

    return *response_status == SERIAL_MODEM_RESPONSE_OK || *response_status == SERIAL_MODEM_RESPONSE_ERROR;
}

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_USART2_UART_Init();
  MX_USART3_UART_Init();
  /* USER CODE BEGIN 2 */

  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */

  Uart serial_modem_uart, lenovo_uart;

  uint8_t lenovo_tx_buffer[256];
  uint8_t serial_modem_tx_buffer[64];
  // +1 becase implementation uses circular buffer which has real capacity of 1 less than buffer size
  uint8_t serial_modem_rx_buffer[256 + 1];

  if(!uart_init(&serial_modem_uart, serial_modem_uart_handle, serial_modem_tx_buffer, sizeof(serial_modem_tx_buffer), serial_modem_rx_buffer, sizeof(serial_modem_rx_buffer))) {
    Error_Handler();
  }

  if(!uart_rx_start(&serial_modem_uart)) {
    Error_Handler();
  }

  if(!uart_init(&lenovo_uart, lenovo_uart_handle, lenovo_tx_buffer, sizeof(lenovo_tx_buffer), NULL, 0)) {
    Error_Handler();
  }

  SerialModem serial_modem;

  if(!serial_modem_init(&serial_modem, &serial_modem_uart)) {
    Error_Handler();
  }

  UART_WRITE_LITERAL(&lenovo_uart, "HELLO LENOVO!\r\n");


  uint8_t command[] = "AT+GMR\r\n";
  // bootloader();

  uint32_t prev_time = HAL_GetTick();
  uint8_t debug[256];
  uint8_t response[256];

  AppState app_state = APP_TIMER;
  while (1)
  {
    uint32_t current_time = HAL_GetTick();

    switch(app_state) {
    case APP_TIMER:
      if(current_time - prev_time > 1000) {
        if(serial_modem_send(&serial_modem, command, sizeof(command) - 1) == SERIAL_MODEM_TASK_STARTED) {
          prev_time = current_time;
          app_state = APP_SERIAL_MODEM_SENDING_COMMAND;
        }      
      }
      break;

    case APP_SERIAL_MODEM_SENDING_COMMAND:
      SerialModemSendStatus send_status;
      if(!serial_modem_is_send_complete(&serial_modem, &send_status)) {
        break;
      }
      
      if(send_status == SERIAL_MODEM_SEND_OK) {
        if(serial_modem_receive(&serial_modem, response, sizeof(response), parse_response_status) == SERIAL_MODEM_TASK_STARTED) {
          app_state = APP_SERIAL_MODEM_RECEIVING_RESPONSE;
        }
      } else if(send_status == SERIAL_MODEM_SEND_TIMEOUT) {
        UART_WRITE_LITERAL(&lenovo_uart, "SerialModem send timed out. Check connection\r\n");
        app_state = APP_TIMER;
      }

      break;

    case APP_SERIAL_MODEM_RECEIVING_RESPONSE:
      uint16_t response_length;
      SerialModemResponseStatus response_status;
      
      if(!serial_modem_is_response_available(&serial_modem, &response_length, &response_status)) {
        break;
      }

      char *status_msg = response_status == SERIAL_MODEM_RESPONSE_ERROR ? "ERROR"
                         : response_status == SERIAL_MODEM_RESPONSE_OK  ? "OK"
                         : response_status == SERIAL_MODEM_RESPONSE_OVERFLOW ? "OVERFLOW"
                         : response_status == SERIAL_MODEM_RESPONSE_TIMEOUT ? "TIMEOUT"
                         : "UNKNOWN";
      int debug_length = snprintf((char *)debug, sizeof(debug), "[%s:%d]:%.*s\r\n", status_msg, response_length, response_length, response);
      uart_write(&lenovo_uart, debug, debug_length);
      app_state = APP_TIMER;

      break;

    default:
      UART_WRITE_LITERAL(&lenovo_uart, "Unknown app state\r\n");
      Error_Handler();
    }

    serial_modem_tick(&serial_modem);
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
  }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Configure the main internal regulator output voltage
  */
  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE3);

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSI;
  RCC_OscInitStruct.PLL.PLLM = 16;
  RCC_OscInitStruct.PLL.PLLN = 336;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV4;
  RCC_OscInitStruct.PLL.PLLQ = 2;
  RCC_OscInitStruct.PLL.PLLR = 2;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_2) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief USART2 Initialization Function
  * @param None
  * @retval None
  */
static void MX_USART2_UART_Init(void)
{

  /* USER CODE BEGIN USART2_Init 0 */

  /* USER CODE END USART2_Init 0 */

  /* USER CODE BEGIN USART2_Init 1 */

  /* USER CODE END USART2_Init 1 */
  huart2.Instance = USART2;
  huart2.Init.BaudRate = 115200;
  huart2.Init.WordLength = UART_WORDLENGTH_8B;
  huart2.Init.StopBits = UART_STOPBITS_1;
  huart2.Init.Parity = UART_PARITY_NONE;
  huart2.Init.Mode = UART_MODE_TX_RX;
  huart2.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart2.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart2) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USART2_Init 2 */

  /* USER CODE END USART2_Init 2 */

}

/**
  * @brief USART3 Initialization Function
  * @param None
  * @retval None
  */
static void MX_USART3_UART_Init(void)
{

  /* USER CODE BEGIN USART3_Init 0 */

  /* USER CODE END USART3_Init 0 */

  /* USER CODE BEGIN USART3_Init 1 */

  /* USER CODE END USART3_Init 1 */
  huart3.Instance = USART3;
  huart3.Init.BaudRate = 115200;
  huart3.Init.WordLength = UART_WORDLENGTH_8B;
  huart3.Init.StopBits = UART_STOPBITS_1;
  huart3.Init.Parity = UART_PARITY_NONE;
  huart3.Init.Mode = UART_MODE_TX_RX;
  huart3.Init.HwFlowCtl = UART_HWCONTROL_RTS_CTS;
  huart3.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart3) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USART3_Init 2 */

  /* USER CODE END USART3_Init 2 */

}

/**
  * @brief GPIO Initialization Function
  * @param None
  * @retval None
  */
static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};
  /* USER CODE BEGIN MX_GPIO_Init_1 */

  /* USER CODE END MX_GPIO_Init_1 */

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOH_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(LD2_GPIO_Port, LD2_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin : B1_Pin */
  GPIO_InitStruct.Pin = B1_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_IT_FALLING;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(B1_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : LD2_Pin */
  GPIO_InitStruct.Pin = LD2_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(LD2_GPIO_Port, &GPIO_InitStruct);

  /* USER CODE BEGIN MX_GPIO_Init_2 */

  /* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */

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
  uint16_t prev_time = HAL_GetTick();
  while (1)
  {
    uint16_t current_time = HAL_GetTick();

    if(current_time - prev_time > 100) {
      HAL_GPIO_TogglePin(LD2_GPIO_Port, LD2_Pin);
      current_time = prev_time;
    }
    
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
