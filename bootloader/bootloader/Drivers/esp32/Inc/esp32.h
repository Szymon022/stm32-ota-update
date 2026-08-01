#ifndef ESP32_H
#define ESP32_H

#define ESP32_AT_BUFFER_SIZE (256U)

#include "serial_modem.h"
#include "esp32_parsers.h"

typedef enum {
    ESP32_STATE_AT,
    ESP32_STATE_ERROR,
} Esp32State;

typedef enum {
    ESP32_AT_IDLE,
    ESP32_AT_SENDING,
    ESP32_AT_RECEIVING,

    ESP32_AT_INIT_BIN_SEND,             // send AT+CIPSEND=x
    ESP32_AT_WAITING_FOR_PROMPT,        // wait for > return
    ESP32_AT_SENDING_BIN,               // send binary data
    ESP32_AT_RECEIVING_BIN_SEND_STATUS, // receive CIPSEND status
    ESP32_AT_RECEIVING_BIN,             // receive response 

    ESP32_AT_RESPONSE_READY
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


    uint8_t cip_send_buffer[32];
    uint16_t response_length;
    Esp32Status response_status;

    const uint8_t *bin_payload;
    uint16_t bin_payload_length;

    uint8_t response_buffer[ESP32_AT_BUFFER_SIZE];
} Esp32;

bool esp32_init(Esp32 *esp32, SerialModem *modem);
void esp32_tick(Esp32 *esp32);

Esp32Status esp32_send_at_command(Esp32 *esp32, uint8_t *command, uint16_t length);
Esp32Status esp32_send_binary(Esp32 *esp32, uint8_t *payload, uint16_t length);
Esp32Status esp32_receive_at_response(Esp32 *esp32, uint8_t **response, uint16_t *response_length);
Esp32Status esp32_receive_binary(Esp32 *esp32, uint8_t **response, uint16_t *response_length);
void esp32_clear_at_response(Esp32 *esp32);

const char *esp32_status_str(Esp32Status status);

#endif // ESP32_H
