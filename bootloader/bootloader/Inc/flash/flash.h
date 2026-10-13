#ifndef FLASH_H
#define FLASH_H

#include <stdint.h>
#include <stdbool.h>

#define FLASH_PROPS_ADDR    (0x08008000)
#define FLASH_STAGING_ADDR  (0x08040000)
#define FLASH_APP_ADDR      (0x08010000)

#define FLASH_PROPS_SECTOR_LEN  (16 * 1024UL)
#define FLASH_STAGING_LEN       (256 * 1024UL)
#define FLASH_APP_LEN           (192 * 1024UL)

bool flash_write_staging_bytes(uint8_t *bytes, uint16_t length, uint32_t offset);
bool flash_write_app_bytes(uint8_t *bytes, uint16_t length, uint32_t offset);

#endif //FLASH_H
