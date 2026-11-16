#ifndef STM32F446XX_HAL_H
#define STM32F446XX_HAL_H

#include <stdint.h>

/*#####################################*/
/*##############  GPIO  ###############*/
/*#####################################*/

typedef struct {
    int dummy;
} UART_HandleTypeDef;

uint32_t HAL_GetTick(void);

/*#####################################*/
/*##############  GPIO # ##############*/
/*#####################################*/

typedef struct { uint32_t dummy; } GPIO_TypeDef;

typedef enum {
    GPIO_PIN_RESET = 0,
    GPIO_PIN_SET = 1
} GPIO_PinState;

void HAL_GPIO_WritePin(GPIO_TypeDef *GPIOx, uint16_t GPIO_Pin, GPIO_PinState PinState);

typedef enum {
    HAL_OK      = 0x00U,
    HAL_ERROR   = 0x01U,
    HAL_BUSY    = 0x02U,
    HAL_TIMEOUT = 0x03U
} HAL_StatusTypeDef;


/*#####################################*/
/*##############  FLASH  ##############*/
/*#####################################*/

typedef struct {
    uint32_t TypeErase;
    uint32_t Banks;
    uint32_t Sector;
    uint32_t NbSectors;
    uint32_t VoltageRange;
} FLASH_EraseInitTypeDef;

#define FLASH_TYPEERASE_SECTORS 0x00000000U
#define FLASH_VOLTAGE_RANGE_3   0x00000002U
#define FLASH_SECTOR_4          4U
#define FLASH_SECTOR_6          6U

HAL_StatusTypeDef HAL_FLASH_Unlock(void);
HAL_StatusTypeDef HAL_FLASH_Lock(void);
HAL_StatusTypeDef HAL_FLASHEx_Erase(FLASH_EraseInitTypeDef *pEraseInit, uint32_t *SectorError);

#endif // STM32F446XX_HAL_H
