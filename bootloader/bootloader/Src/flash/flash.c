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

bool flash_erase_app_bank(AppBank bank)
{
    FLASH_EraseInitTypeDef erase;
    erase.TypeErase = FLASH_TYPEERASE_SECTORS;
    erase.VoltageRange = FLASH_VOLTAGE_RANGE_3;

    if(bank == APP_BANK_0) {
        erase.Sector = FLASH_SECTOR_4;
        erase.NbSectors = 2; // erase 4 and 5 sectors - app0 sectors
    } else if(bank == APP_BANK_1){
        erase.Sector = FLASH_SECTOR_6;
        erase.NbSectors = 2; //erase 6 and 7 sector - app0 sectors
    } else {
        return false;
    }

    uint32_t sector_error = 0;
    if(HAL_FLASHEx_Erase(&erase, &sector_error) != HAL_OK) {
        return false;
    }

    return true;
}
