#ifndef FLASH_H
#define FLASH_H

#include <stdint.h>
#include <stdbool.h>


#ifdef TEST

#define FLASH_PROPS_SECTOR_LEN  (16 * 1024UL)
#define FLASH_STAGING_LEN       (256 * 1024UL)
#define FLASH_APP_LEN           (192 * 1024UL)

extern uint8_t flash_props[FLASH_PROPS_SECTOR_LEN];
extern uint8_t flash_staging[FLASH_StAGING_LEN];
extern uint8_t flash_app[FLASH_APP_LEN];

#define FLASH_PROPS_ADDR    ((uintptr_t)flash_props)
#define FLASH_STAGING_ADDR  ((uintptr_t)flash_staging)
#define FLASH_APP_ADDR      ((uintptr_t)flash_app)

#else

#define FLASH_PROPS_ADDR    (0x08008000)
#define FLASH_STAGING_ADDR  (0x08040000)

#define FLASH_APP0_ADDR     (0x08010000)
#define FLASH_APP1_ADDR     (FLASH_STAGING_ADDR)

#define FLASH_PROPS_SECTOR_LEN  (16 * 1024UL)
#define FLASH_STAGING_LEN       (256 * 1024UL)
#define FLASH_APP0_LEN          (192 * 1024UL)
#define FLASH_APP1_LEN          (192 * 1024UL)

#endif // TEST

/*
 * Requires unlocked flash with HAL_Unlock(). Doesn't lock the flash after finished work.
 */
bool flash_write(uint32_t addr, const uint8_t *data, uint32_t length);

#endif //FLASH_H
