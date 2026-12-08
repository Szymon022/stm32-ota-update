#include "bootloader.h"
#include <stdint.h>
#include "crc.h"
#include "flash/flash.h"
#include "flash/props.h"
#include "stm32f4xx_hal.h"
#include "stm32f4xx_hal_rcc.h"
#include "stm32f4xx_hal_uart.h"

extern UART_HandleTypeDef huart2;
extern UART_HandleTypeDef huart3;

typedef void (*reset_handler_t)(void);

static bool is_app_bootable(void);
static void jump_to_main(void);

void bootloader(void) {
    if(is_app_bootable()) {
        jump_to_main();
    }
}

static bool is_app_bootable(void)
{
    Properties props;
    BankInfo *bank = &props.banks[0];

    if(!get_props(&props) || bank->state != BANK_CONFIRMED) {
        return false;
    }

    if(bank->length == 0 || bank->length > FLASH_APP0_LEN) {
        return false;
    }

    const uint8_t *app_bytes = (const uint8_t *)FLASH_APP0_ADDR;
    if(crc32_calc(app_bytes, bank->length) != bank->crc32) {
        return false;
    }

    const uint32_t *vector_table = (const uint32_t *)FLASH_APP0_ADDR;
    uint32_t sp = vector_table[0];
    uint32_t reset = vector_table[1];

    if(sp < 0x20000000u || sp > 0x20020000u) return false;
    if(reset < FLASH_APP0_ADDR || reset >= FLASH_APP0_ADDR + FLASH_APP0_LEN || !(reset & 1u)) return false;
    return true;
}

static void jump_to_main(void) {
    uint32_t *app_vector_table = (uint32_t*)FLASH_APP0_ADDR;

    uint32_t sp = app_vector_table[0];
    uint32_t reset_handler_address = app_vector_table[1];

    reset_handler_t reset_handler = (reset_handler_t) reset_handler_address;

    HAL_UART_DeInit(&huart2);
    HAL_UART_DeInit(&huart3);

    HAL_DeInit();
    HAL_RCC_DeInit();

    __disable_irq();

    // stop SysTick and clear all NVIC enables and pending bits
    SysTick->CTRL = 0;
    SysTick->LOAD = 0;
    SysTick->VAL  = 0;
    for(uint32_t i = 0; i < 8; i++) {
        NVIC->ICER[i] = 0xFFFFFFFFu;
        NVIC->ICPR[i] = 0xFFFFFFFFu;
    }

    SCB->VTOR = FLASH_APP0_ADDR;
    __set_MSP(sp);
    __DSB();
    __ISB();

    reset_handler();
}


