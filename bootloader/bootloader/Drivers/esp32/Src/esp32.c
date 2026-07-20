#include "esp32.h"

bool esp32_init(Esp32 *esp32, Uart *uart, uint8_t *command_buffer, uint8_t n) {
    if(esp32 == NULL || uart == NULL || command_buffer == NULL) {
        return false;
    }

    esp32->uart = uart;
    esp32->command_buffer = command_buffer;
    esp32->buffer_size = n;
    return true;
}
