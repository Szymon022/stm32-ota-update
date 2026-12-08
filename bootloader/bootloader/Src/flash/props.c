#include "flash/props.h"
#include "flash/flash.h"
#include "stm32f4xx_hal.h"
#include <stddef.h>
#include <stdint.h>
#include <string.h>

bool get_props(Properties *props)
{
    if(!props) return false;

    Properties *flash_props = (Properties *)FLASH_PROPS_ADDR;
    memcpy(props, flash_props, sizeof(Properties));

    if(props->magic != PROPS_MAGIC) {
        memset(props, 0, sizeof(Properties));
    } 

    if(props->app0_valid != 1) {
        props->app0_valid = 0;
    }

    if(props->app1_valid != 1) {
        props->app1_valid = 0;
    }

    return true;
}

bool save_props(Properties *props)
{
    if(!props) return false;
    if(HAL_FLASH_Unlock() != HAL_OK) return false;
    props->magic = PROPS_MAGIC;

    FLASH_EraseInitTypeDef erase;
    erase.TypeErase = FLASH_TYPEERASE_SECTORS;
    erase.Sector = FLASH_SECTOR_2;
    erase.NbSectors = 1;
    erase.VoltageRange = FLASH_VOLTAGE_RANGE_3;

    uint32_t sector_error;
    if(HAL_FLASHEx_Erase(&erase, &sector_error) != HAL_OK) {
        HAL_FLASH_Lock();
        return false;
    }

    uint8_t *props_bytes = (uint8_t *)props;
    bool success = true;
    for(size_t i = 0; i < sizeof(Properties); i++) {
        if(HAL_FLASH_Program(FLASH_TYPEPROGRAM_BYTE, FLASH_PROPS_ADDR + i, props_bytes[i]) != HAL_OK) {
            success = false;
            break;
        }
    }

    HAL_FLASH_Lock();
    return success;
}
