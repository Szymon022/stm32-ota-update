#ifndef PROPS_H
#define PROPS_H

#include "flash.h"
#include <stdint.h>
#include <stdbool.h>
#include <assert.h>

#define PROPS_MAGIC 0xcafebabe

typedef enum {
    BANK_INVALID    = 0,
    BANK_PENDING    = 1,
    BANK_CONFIRMED  = 2
} BankState;

typedef struct {
    uint32_t version;
    uint32_t length;
    uint32_t crc32;
    BankState state;
} BankInfo;

typedef struct {
    uint32_t magic;
    BankInfo banks[2];
    uint8_t active_bank; // 0 or 1
} Properties;

static_assert(sizeof(Properties) <= FLASH_PROPS_SECTOR_LEN, "Properties struct exceeded FLASH_PROPS_SECTOR_LEN!");

bool get_props(Properties *props);
bool save_props(Properties *props);

#endif //PROPS_H
