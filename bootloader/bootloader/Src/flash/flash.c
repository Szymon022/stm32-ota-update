#include "flash.h"
#include <string.h>
#include "stm32f4xx_hal.h"

bool flash_write(uint32_t addr, const uint8_t *data, uint32_t length)
{
    uint32_t i = 0;

    for (i = 0; i + 4 <= length; i += 4) {
        uint32_t w;
        memcpy(&w, data + i, 4);
        if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, addr + i, w) != HAL_OK) {
            return false;
        }
    }

    if (i < length) {
        uint32_t w = 0xFFFFFFFFu;
        memcpy(&w, data + i, length - i);
        if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, addr + i, w) != HAL_OK) {
            return false;
        }
    }

    return true;
}
