#include "bootloader.h"

typedef void (*reset_handler_t)(void);

static void jump_to_main() {
    uint32_t *app_vector_table = (uint32_t*)APP_VECTOR_TABLE_ADDRESS;
    uint32_t reset_handler_address = app_vector_table[RESET_HANDLER_INDEX];

    reset_handler_t reset_handler = (reset_handler_t) reset_handler_address;
    reset_handler();
}

void bootloader() {
    jump_to_main();
}

