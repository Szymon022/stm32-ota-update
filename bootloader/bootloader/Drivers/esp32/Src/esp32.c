#include "esp32.h"

bool esp32_init(Esp32 *esp32, Uart *uart) {
    if(esp32 == NULL || uart == NULL) {
        return false;
    }

    esp32->uart = uart;
    esp32->command_buffer = NULL;
    esp32->buffer_size = 0;
    return true;
}
