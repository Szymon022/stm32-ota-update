#ifndef FLASH_H
#define FLASH_H

#include <stdint.h>
#include <stdbool.h>


#ifdef TEST

#define FLASH_PROPS_SECTOR_LEN  (16 * 1024UL)
#define FLASH_APP0_LEN          (192 * 1024UL)
#define FLASH_APP1_LEN          (192 * 1024UL)

extern uint8_t flash_props[FLASH_PROPS_SECTOR_LEN];
extern uint8_t flash_app0[FLASH_APP0_LEN];
extern uint8_t flash_app1[FLASH_APP1_LEN];

#define FLASH_PROPS_ADDR     ((uintptr_t)flash_props)
#define FLASH_APP0_ADDR      ((uintptr_t)flash_app0)
#define FLASH_APP0_ADDR      ((uintptr_t)flash_app1)

#else

#define FLASH_PROPS_ADDR    (0x08008000u)
#define FLASH_APP0_ADDR     (0x08010000u)
#define FLASH_APP1_ADDR     (0x08040000u)

#define FLASH_PROPS_SECTOR_LEN  (16 * 1024UL)
#define FLASH_APP0_LEN          (192 * 1024UL)
#define FLASH_APP1_LEN          (192 * 1024UL)

#endif // TEST

typedef enum {
    APP_BANK_0 = 0u,
    APP_BANK_1 = 1u,
    __app_bank_count
} AppBank;

/*
 * Requires unlocked flash with HAL_Unlock(). Doesn't lock the flash after finished work.
 */
bool flash_write(uint32_t addr, const uint8_t *data, uint32_t length);

/*
 * Erases APP_BANK_0 (bank_number=0) or APP_BANK_1 (bank_number=1)
 */
bool flash_erase_app_bank(AppBank bank);

/*
 * Returns FLASH addr for given bank.
 */
static inline uint32_t flash_bank_addr(AppBank bank)
{
    static const uint32_t addr[] = {
        [APP_BANK_0] = FLASH_APP0_ADDR,
        [APP_BANK_1] = FLASH_APP1_ADDR
    };

    return (bank < __app_bank_count) ? addr[bank] : 0u;
}

/*
 * Returns FLASH len for given bank.
 */
static inline uint32_t flash_bank_length(AppBank bank)
{
    static const uint32_t len[] = {
        [APP_BANK_0] = FLASH_APP0_LEN,
        [APP_BANK_1] = FLASH_APP1_LEN
    };

    return (bank < __app_bank_count) ? len[bank] : 0u;
}

#endif //FLASH_H
