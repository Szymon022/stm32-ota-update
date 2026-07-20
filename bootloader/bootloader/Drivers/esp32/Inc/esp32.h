#ifndef ESP32_H
#define ESP32_H

#include "uart.h"

typedef struct {
    Uart *uart;
    uint8_t *command_buffer;
    uint8_t buffer_size;
} Esp32;

bool esp32_init(Esp32 *esp32, Uart *uart);

#endif // ESP32_H
