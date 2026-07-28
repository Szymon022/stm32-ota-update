#ifndef ESP32_H
#define ESP32_H

#define ESP32_AT_BUFFER_SIZE (256U)

#include "serial_modem.h"

typedef enum {
    ESP32_STATE_ERROR,
    ESP32_STATE_AT,
    ESP32_STATE_PASSTHROUGH,

    ESP32_SENDING_AT_COMMAND,
    ESP32_RECEIVING_AT_RESPONSE,

    ESP32_ENABLING_WIFI_MODE,
    ESP32_CONNECTING_TO_WIFI,
    ESP32_CONNECTING_TO_SERVER,
    ESP32_ENABLING_PASSTHROUGH_RECEIVING_MODE,
    ESP32_ENTERING_PASSTHROUGH_SENDING_MODE,
    ESP32_EXITTING_PASSTHROUGH_MODE
} Esp32State;

typedef enum {
    ESP32_AT_RESPONSE_OK,
    ESP32_AT_RESPONSE_ERROR,
    ESP32_AT_RESPONSE_TIMEOUT,
    ESP32_AT_RESPONSE_OVERFLOW,
    ESP32_AT_RESPONSE_PENDING,
    ESP32_AT_RESPONSE_UNAVAILABLE,
    ESP32_AT_RESPONSE_INVALID_ARG,
} Esp32AtResponseStatus;

typedef enum {
    ESP32_AT_SEND_OK,
    ESP32_AT_SEND_BUSY,
    ESP32_AT_SEND_INVALID_STATE,
    ESP32_AT_SEND_INVALID_ARG,
} Esp32AtSendStatus;

typedef struct {
    Esp32State state;
    SerialModem *modem;
    uint8_t response_buffer[ESP32_AT_BUFFER_SIZE];
} Esp32;

bool esp32_init(Esp32 *esp32, SerialModem *modem);
void esp32_tick(Esp32 *esp32);

bool esp32_enable_passthrough(Esp32 *esp32);
bool esp32_exit_passthrough(Esp32 *esp32);

Esp32AtSendStatus esp32_send_at_command(Esp32 *esp32, uint8_t *command, uint16_t length);
Esp32AtResponseStatus esp32_receive_at_response(
    Esp32 *esp32,
    uint8_t *response,
    uint16_t *response_length,
    uint16_t max_response_length
);

#endif // ESP32_H
