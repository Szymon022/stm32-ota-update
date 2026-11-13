#ifndef STM32F446XX_HAL_H
#define STM32F446XX_HAL_H

#include <stdint.h>

typedef struct {
    int dummy;
} UART_HandleTypeDef;

uint32_t HAL_GetTick(void);

typedef struct { uint32_t dummy; } GPIO_TypeDef;

typedef enum {
    GPIO_PIN_RESET = 0,
    GPIO_PIN_SET = 1
} GPIO_PinState;

void HAL_GPIO_WritePin(GPIO_TypeDef *GPIOx, uint16_t GPIO_Pin, GPIO_PinState PinState);

#endif // STM32F446XX_HAL_H
