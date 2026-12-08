#include "flash/props.h"
#include "flash/flash.h"
#include "stm32f4xx_hal.h"
#include <stddef.h>
#include <stdint.h>
#include <string.h>

static bool is_valid_bank_state_val(BankState state)
{
    return (state == BANK_INVALID) ||
           (state == BANK_PENDING) ||
           (state == BANK_CONFIRMED);
}

bool get_props(Properties *props)
{
    if(!props) return false;

    Properties *flash_props = (Properties *)FLASH_PROPS_ADDR;
    memcpy(props, flash_props, sizeof(Properties));

    if(props->magic != PROPS_MAGIC) {
        memset(props, 0, sizeof(Properties));
    } 

    if(props->active_bank > 1) {
        props->active_bank = 0;
    }

    for (size_t i = 0; i < 2; i++) {
        if (!is_valid_bank_state_val(props->banks[i].state)) {
            memset(&props->banks[i], 0, sizeof(BankInfo));
        }
    }

    return true;
}

bool save_props(Properties *props)
{
    if (!props) return false;
    if (props->active_bank > 1) return false;

    Properties clean_props;
    memset(&clean_props, 0, sizeof(Properties));
    clean_props.magic = PROPS_MAGIC;
    clean_props.banks[0] = props->banks[0];
    clean_props.banks[1] = props->banks[1];
    clean_props.active_bank = props->active_bank;

    if (HAL_FLASH_Unlock() != HAL_OK) return false;

    FLASH_EraseInitTypeDef erase = {0};
    erase.TypeErase = FLASH_TYPEERASE_SECTORS;
    erase.Sector = FLASH_SECTOR_2;
    erase.NbSectors = 1;
    erase.VoltageRange = FLASH_VOLTAGE_RANGE_3;

    uint32_t sector_error = 0;
    if (HAL_FLASHEx_Erase(&erase, &sector_error) != HAL_OK) {
        HAL_FLASH_Lock();
        return false;
    }

    const uint8_t *props_bytes = (const uint8_t *)&clean_props;
    bool success = true;
    for (size_t i = 0; i < sizeof(Properties); i++) {
        if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_BYTE, FLASH_PROPS_ADDR + i, props_bytes[i]) != HAL_OK) {
            success = false;
            break;
        }
    }

    HAL_FLASH_Lock();
    return success;
}
