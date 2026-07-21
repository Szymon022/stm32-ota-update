#ifndef ESP32_COMMANDS_H
#define ESP32_COMMANDS_H

#include "esp32.h"

typedef enum {
    ESP32_COMMAND_TOO_LONG,
    ESP32_COMMAND_ERROR,
    ESP32_COMMAND_MISSING_LINE_END,
    ESP32_COMMAND_SEND
} Esp32CommandStatus;

Esp32CommandStatus esp32_command_send_blocking(const Esp32 *esp32, const uint8_t *command, const uint8_t n);
uint16_t esp32_receive_response_blocking(Esp32 *esp32, uint8_t *response, const uint16_t n);


#endif // ESP32_COMMANDS_H
