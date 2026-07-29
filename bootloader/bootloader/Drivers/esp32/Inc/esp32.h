#ifndef ESP32_H
#define ESP32_H

#define ESP32_AT_BUFFER_SIZE (256U)

#include "serial_modem.h"

typedef enum {
    ESP32_STATE_AT,
    ESP32_STATE_PASSTHROUGH,
    ESP32_STATE_ERROR,
    ESP32_ENABLING_WIFI_MODE,
    ESP32_CONNECTING_TO_WIFI,
    ESP32_CONNECTING_TO_SERVER,
    ESP32_ENABLING_PASSTHROUGH_RECEIVING_MODE,
    ESP32_ENTERING_PASSTHROUGH_SENDING_MODE,
    ESP32_EXITTING_PASSTHROUGH_MODE
} Esp32State;

typedef enum {
    ESP32_AT_IDLE,
    ESP32_AT_SENDING,
    ESP32_AT_RECEIVING,
    ESP32_AT_RESPONSE_READY,
} Esp32AtState;


typedef enum {
    ESP32_STATUS_OK,
    ESP32_STATUS_ERROR,
    ESP32_STATUS_TIMEOUT,
    ESP32_STATUS_OVERFLOW,
    ESP32_STATUS_PENDING,
    ESP32_STATUS_UNAVAILABLE,
    ESP32_STATUS_INVALID_ARG,
    ESP32_STATUS_INVALID_STATE
} Esp32Status;

typedef struct {
    SerialModem *modem;
    Esp32State state;
    Esp32AtState at_state;

    uint16_t response_length;
    Esp32Status response_status;
    uint8_t response_buffer[ESP32_AT_BUFFER_SIZE];
} Esp32;

bool esp32_init(Esp32 *esp32, SerialModem *modem);
void esp32_tick(Esp32 *esp32);

bool esp32_enable_passthrough(Esp32 *esp32);
bool esp32_exit_passthrough(Esp32 *esp32);

Esp32Status esp32_send_at_command(Esp32 *esp32, uint8_t *command, uint16_t length);
Esp32Status esp32_receive_at_response(Esp32 *esp32, uint8_t **response, uint16_t *response_length);
void esp32_clear_at_response(Esp32 *esp32);

const char *esp32_status_str(Esp32Status status);

#endif // ESP32_H
