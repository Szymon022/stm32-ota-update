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
#include "crc.h"
#include "flash.h"
#include "props.h"
#include "stm32f4xx_hal.h"
#include "uart.h"
#include <inttypes.h>
#include "serial_modem.h"
#include "socket_client.h"
#include "esp32.h"
#include "esp32_init.h"
#include <stdio.h>
#include <string.h>
#include "secrets.h"
#include "update/updater.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

typedef enum {
    APP_IDLE,
    APP_START_UPDATE,
    APP_UPDATING,
    APP_VERYFING_BOOT,
    APP_BOOTING,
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
UART_HandleTypeDef *esp32_uart_handle = &huart3;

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
static Uart esp32_uart, lenovo_uart;

static AppState app_state = APP_START_UPDATE;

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
  static uint8_t serial_modem_rx_buffer[4*1024];

  bool serial_init = uart_init(
    &esp32_uart, 
    esp32_uart_handle,
    serial_modem_tx_buffer,
    sizeof(serial_modem_tx_buffer),
    serial_modem_rx_buffer, 
    sizeof(serial_modem_rx_buffer)
  );

  if(!serial_init) {
    Error_Handler();
  }

  if(!uart_rx_start(&esp32_uart)) {
    Error_Handler();
  }

  if(!uart_init(&lenovo_uart, lenovo_uart_handle, lenovo_tx_buffer, sizeof(lenovo_tx_buffer), NULL, 0)) {
    Error_Handler();
  }

  static Esp32 esp32;
  if(!esp32_init(&esp32, &esp32_uart, NULL, NULL, NULL)) {
    Error_Handler();
  }

  static EspInit init;
  if(!espinit(&init, &esp32, WIFI_NAME, WIFI_PASSWORD, ESP32_EN_GPIO_Port, ESP32_EN_Pin)) {
      Error_Handler();
  }

  while(init.state != ESP_INIT_ERROR && init.state != ESP_INIT_DONE) {
      espinit_tick(&init);
  }

  UART_WRITE_LITERAL(&lenovo_uart, "\r\n");
  if(init.state == ESP_INIT_ERROR) {
      UART_WRITE_LITERAL(&lenovo_uart, "[BOOTLOADER]: ESP INIT ERROR\r\n");
  } else {
      UART_WRITE_LITERAL(&lenovo_uart, "[BOOTLOADER]: ESP INIT DONE\r\n");
  }

  static SocketClient sc;
  if(!socket_init(&sc, &esp32, NULL, NULL, &sc)) {
      Error_Handler();
  }
  UART_WRITE_LITERAL(&lenovo_uart, "[BOOTLOADER]: Initialized SocketClient\r\n");

  static Updater u;

  if(!updater_init(&u, &sc, &lenovo_uart)) {
      Error_Handler();
  }
  UART_WRITE_LITERAL(&lenovo_uart, "[BOOTLOADER]: Initialized Updater\r\n");

  while (1)
  {

    switch(app_state) {
        case APP_IDLE:
            break;
        case APP_START_UPDATE: 
        {
            updater_start_update(&u);
            app_state = APP_UPDATING;
            break;
        }

        case APP_UPDATING:
        {
            if(u.state == UPDATER_ERROR) {
                UART_WRITE_LITERAL(&lenovo_uart, "[BOOTLOADER]: Updater finished work with error\r\n");
                app_state = APP_VERYFING_BOOT;
            } else if(u.state == UPDATER_FINISHED) {
                UART_WRITE_LITERAL(&lenovo_uart, "[BOOTLOADER]: Updater finished work\r\n");
                app_state = APP_VERYFING_BOOT;
            }
            break;
        }

        case APP_VERYFING_BOOT:
        {
            Properties props;
            if(!get_props(&props)) {
                UART_WRITE_LITERAL(&lenovo_uart, "[BOOTLOADER]: Failed to get props at APP_VERYFING_BOOT\r\n");
                app_state = APP_IDLE;
                break;
            }

            BankInfo *active_bank = &props.banks[props.active_bank];

            if(active_bank->state != BANK_CONFIRMED) {
                UART_WRITE_LITERAL(&lenovo_uart, "[BOOTLOADER]: bank_state != BANK_CONFIRMED, unable to boot\r\n");
                app_state = APP_IDLE;
                break;
            }

            if(active_bank->length == 0 || active_bank->length > flash_bank_length(props.active_bank)) {
                UART_WRITE_LITERAL(&lenovo_uart, "[BOOTLOADER]: Invalid firmware length. Unable to boot\r\n");
                app_state = APP_IDLE;
                break;
            }

            if(active_bank->crc32 != crc32_calc((const uint8_t *)flash_bank_addr(props.active_bank), active_bank->length)) {
                UART_WRITE_LITERAL(&lenovo_uart, "[BOOTLOADER]: Invalid app image crc. Unable to boot\r\n");
                app_state = APP_IDLE;
                break;
            }

            UART_WRITE_LITERAL(&lenovo_uart, "[BOOTLOADER]: Veryfied app image\r\n");

            app_state = APP_BOOTING;
            break;
        }

        case APP_BOOTING:
        {
            UART_WRITE_LITERAL(&lenovo_uart, "[BOOTLOADER]: Booting...\r\n");
            HAL_Delay(1000);
            bootloader();

            // this will execute only if bootloader() returned, so only when app is bootable
            UART_WRITE_LITERAL(&lenovo_uart, "[BOOTLOADER]: Failed to boot.\r\n");
            app_state = APP_IDLE;
        }

        default:
        {
            UART_WRITE_LITERAL(&lenovo_uart, "[BOOTLOADER]: Unknown app state\r\n");
            Error_Handler();
        }
    }
    updater_tick(&u);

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
  HAL_GPIO_WritePin(ESP32_EN_GPIO_Port, ESP32_EN_Pin, GPIO_PIN_SET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(LD2_GPIO_Port, LD2_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin : B1_Pin */
  GPIO_InitStruct.Pin = B1_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_IT_FALLING;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(B1_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : ESP32_EN_Pin */
  GPIO_InitStruct.Pin = ESP32_EN_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_OD;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(ESP32_EN_GPIO_Port, &GPIO_InitStruct);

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
