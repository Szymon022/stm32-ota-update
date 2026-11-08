#ifndef PROPS_H
#define PROPS_H

#include "flash.h"
#include <stdint.h>
#include <stdbool.h>
#include <assert.h>

#define PROPS_MAGIC 0xcafebabe
typedef struct {
    uint32_t magic;
    uint32_t fw_version;
    uint32_t fw_length;
    uint32_t fw_crc;
    uint8_t app_valid;
} Properties;

static_assert(sizeof(Properties) <= FLASH_PROPS_SECTOR_LEN, "Properties struct exceeded FLASH_PROPS_SECTOR_LEN!");

bool get_props(Properties *props);
bool save_props(Properties *props);

#endif //PROPS_H
