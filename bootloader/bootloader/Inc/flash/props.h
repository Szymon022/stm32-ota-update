#ifndef PROPS_H
#define PROPS_H

#include "flash.h"
#include <stdint.h>
#include <stdbool.h>
#include <assert.h>

#define PROPS_MAGIC 0xcafebabe

typedef enum {
    APP_BANK_0 = 0,
    APP_BANK_1 = 1
} AppBankSelection;

typedef struct {
    uint32_t magic;
    uint32_t app0_fw_version;
    uint32_t app0_fw_length;
    uint32_t app0_fw_crc;
    uint8_t  app0_valid;
    uint32_t app1_fw_version;
    uint32_t app1_fw_length;
    uint32_t app1_fw_crc;
    uint8_t  app1_valid;
    AppBankSelection app_bank_selection;
} Properties;

static_assert(sizeof(Properties) <= FLASH_PROPS_SECTOR_LEN, "Properties struct exceeded FLASH_PROPS_SECTOR_LEN!");

bool get_props(Properties *props);
bool save_props(Properties *props);

#endif //PROPS_H
