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
#include "uart.h"
#include <inttypes.h>
#include "flash/props.h"
#include "serial_modem.h"
#include "socket_client.h"
#include "esp32.h"
#include "esp32_init.h"
#include <stdio.h>
#include <string.h>
#include "secrets.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

typedef enum {
  APP_TIMER,
  APP_CONNECTING_TCP,
  APP_WAIT_CONNECTING_TCP,
  APP_SENDING_BINARY,
  APP_WAIT_SENDING_BINARY,
  APP_WAIT_FOR_RECEIVE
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

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
static Uart serial_modem_uart, lenovo_uart;
static uint8_t debug[256];
static uint16_t debug_length;

static AppState app_state = APP_CONNECTING_TCP;
static void on_network_status_changed(bool is_connected, void *context)
{
    if(is_connected) {
        UART_WRITE_LITERAL(&lenovo_uart, "TCP connected\r\n");
        app_state = APP_TIMER;
    } else {
        UART_WRITE_LITERAL(&lenovo_uart, "TCP disconnected. Trying to recover\r\n");
        app_state = APP_CONNECTING_TCP;
    }
}

static void on_packet_received(SocketStatus status, uint8_t *data, uint16_t length, void *context)
{
    if(!context) return;

    if(status == SOCKET_STATUS_OK) {
        debug_length = snprintf((char *)debug, sizeof(debug), "Received [%d bytes]: |%.*s|\n", length, length, data);
    } else {
        debug_length = snprintf((char *)debug, sizeof(debug), "Received status %d\n", status); 
    }
    app_state = APP_TIMER;
    uart_write(&lenovo_uart, debug, debug_length);
}

static void on_binary_send(SocketStatus status, void *context)
{
    if(status == SOCKET_STATUS_OK) {
        UART_WRITE_LITERAL(&lenovo_uart, "Binary send\r\n");
        app_state = APP_WAIT_FOR_RECEIVE;
        return;
    } else if(status == SOCKET_STATUS_TIMEOUT) {
        UART_WRITE_LITERAL(&lenovo_uart, "Binary send timeout. Retrying.\r\n");
    } else if(status == SOCKET_STATUS_ERROR) {
        UART_WRITE_LITERAL(&lenovo_uart, "Binary send error. Retrying\r\n");
    } else if(status == SOCKET_STATUS_OVERFLOW) {
        UART_WRITE_LITERAL(&lenovo_uart, "Binary send overflow. Retrying\r\n");
    }
    app_state = APP_TIMER;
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


  static uint8_t lenovo_tx_buffer[256*4*4];
  static uint8_t serial_modem_tx_buffer[1024];
  // +1 becase implementation uses circular buffer which has real capacity of 1 less than buffer size
  static uint8_t serial_modem_rx_buffer[1024];

  bool serial_init = uart_init(
    &serial_modem_uart, 
    serial_modem_uart_handle,
    serial_modem_tx_buffer,
    sizeof(serial_modem_tx_buffer),
    serial_modem_rx_buffer, 
    sizeof(serial_modem_rx_buffer)
  );

  if(!serial_init) {
    Error_Handler();
  }

  if(!uart_rx_start(&serial_modem_uart)) {
    Error_Handler();
  }

  if(!uart_init(&lenovo_uart, lenovo_uart_handle, lenovo_tx_buffer, sizeof(lenovo_tx_buffer), NULL, 0)) {
    Error_Handler();
  }

  static SerialModem serial_modem;

  if(!serial_modem_init(&serial_modem, &serial_modem_uart)) {
    Error_Handler();
  }

  Esp32 esp32;
  if(!esp32_init(&esp32, &serial_modem_uart, NULL, NULL, NULL)) {
    Error_Handler();
  }

  EspInit init;
  if(!espinit(&init, &esp32, WIFI_NAME, WIFI_PASSWORD)) {
      Error_Handler();
  }

  while(init.state != ESP_INIT_ERROR && init.state != ESP_INIT_DONE) {
      espinit_tick(&init);
  }

  if(init.state == ESP_INIT_ERROR) {
      UART_WRITE_LITERAL(&lenovo_uart, "ESP INIT ERROR\r\n");
  } else {
      UART_WRITE_LITERAL(&lenovo_uart, "ESP INIT DONE\r\n");
  }

  SocketClient sc;
  if(!socket_init(&sc, &esp32, on_network_status_changed, on_packet_received, &sc)) {
      Error_Handler();
  }
  UART_WRITE_LITERAL(&lenovo_uart, "Initialized SocketClient\r\n");

  Properties props;

  if(!get_props(&props)) {
      UART_WRITE_LITERAL(&lenovo_uart, "Failed to read props\r\n");
  } else {
      uint16_t written = snprintf((char *)debug, sizeof(debug), "Read props [fw_version=%lu]\r\n", props.fw_version);
      uart_write(&lenovo_uart, debug, written);
  }

  uint32_t prev_time = HAL_GetTick();

  uint32_t last_send = prev_time;
  uint32_t last_try_connect = prev_time;

  while (1)
  {
    uint32_t current_time = HAL_GetTick();

    switch(app_state) {
        case APP_CONNECTING_TCP:
        {
            if(current_time - last_try_connect >= 10000) {
                UART_WRITE_LITERAL(&lenovo_uart, "Trying reconnect to TCP\r\n");
                SocketTaskStatus s = socket_connect(&sc, OTA_SERVER_IP, OTA_SERVER_PORT);
                if(s == SOCKET_TASK_REJECTED) {
                    Error_Handler();
                } else if(s == SOCKET_TASK_STARTED) {
                    app_state = APP_WAIT_CONNECTING_TCP;
                    last_try_connect = current_time;
                }
            }
            break;
        }

        case APP_WAIT_CONNECTING_TCP:
            break;
            
        case APP_TIMER: 
        {
            if(current_time - last_send >= 200) {
                SocketTaskStatus s = socket_send(&sc, (uint8_t *)"Hello world!", 14, on_binary_send);
                if(s == SOCKET_TASK_STARTED) {
                    app_state = APP_SENDING_BINARY;
                    last_send = current_time;
                } else if(s == SOCKET_TASK_REJECTED) {
                    Error_Handler();
                }
            }
            break;
        }

        case APP_SENDING_BINARY: 
            break;

        case APP_WAIT_FOR_RECEIVE:
            break;

        default:
        {
            UART_WRITE_LITERAL(&lenovo_uart, "Unknown app state\r\n");
            Error_Handler();
        }
    }
    socket_tick(&sc);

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
  HAL_GPIO_WritePin(LD2_GPIO_Port, LD2_Pin, GPIO_PIN_SET);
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
