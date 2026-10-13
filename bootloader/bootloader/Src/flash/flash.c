#include "flash.h"
#include "stm32f4xx_hal.h"

bool write_staging_bytes(uint8_t *bytes, uint16_t length, uint32_t offset)
{
    if(!bytes || length == 0) return false;
    if(offset + length > FLASH_STAGING_LEN) return false;
    if(HAL_FLASH_Unlock() != HAL_OK) return false;

    bool success = true;
    for(uint32_t i = 0; i < length; i++) {
        if(HAL_FLASH_Program(FLASH_TYPEPROGRAM_BYTE, FLASH_STAGING_ADDR + offset + i, bytes[i]) != HAL_OK) {
            success = false;
            break;
        }
    }

    HAL_FLASH_Lock();
    return success;
}

bool write_app_bytes(uint8_t *bytes, uint16_t length, uint32_t offset)
{
    if(!bytes || length == 0) return false;
    if(offset + length > FLASH_APP_LEN) return false;
    if(HAL_FLASH_Unlock() != HAL_OK) return false;

    bool success = true;
    for(uint32_t i = 0; i < length; i++) {
        if(HAL_FLASH_Program(FLASH_TYPEPROGRAM_BYTE, FLASH_APP_ADDR + offset + i, bytes[i]) != HAL_OK) {
            success = false;
            break;
        }
    }

    HAL_FLASH_Lock();
    return success;
}
