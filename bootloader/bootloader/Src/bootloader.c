#include "bootloader.h"

typedef void (*reset_handler_t)(void);

static void jump_to_main() {
    uint32_t *isr_vector_entry = (uint32_t*)APP_RESET_HANDLER_ADDRESS;
    uint32_t *reset_handler_entry = (uint32_t*)(*isr_vector_entry);

    reset_handler_t reset_handler = (reset_handler_t) reset_handler_entry;
    reset_handler();
}

void bootloader() {
    jump_to_main();
}

