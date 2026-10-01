#ifndef STM32F446XX_HAL_H
#define STM32F446XX_HAL_H

#include <stdint.h>

typedef struct {
    int dummy;
} UART_HandleTypeDef;

uint32_t HAL_GetTick(void);

#endif // STM32F446XX_HAL_H
