#ifndef ESP32_H
#define ESP32_H

#define ESP32_AT_BUFFER_SIZE (256U)

#include "serial_modem.h"

typedef enum {
    ESP32_STATE_AT,
    ESP32_STATE_ERROR,
} Esp32State;

typedef enum {
    ESP32_AT_IDLE,
    ESP32_AT_SENDING,
    ESP32_AT_RECEIVING,

    // send binary states
    ESP32_AT_INIT_BIN_SEND,             // send AT+CIPSEND=x
    ESP32_AT_WAITING_FOR_PROMPT,        // wait for > return
    ESP32_AT_SENDING_BIN,               // send binary data
    ESP32_AT_RECEIVING_BIN_SEND_STATUS, // receive CIPSEND status

    ESP32_AT_RECEIVING_BIN,             // receive response 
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

// new better structured statuses
typedef enum {
    ESP32_SEND_PENDING,
    ESP32_SEND_OK,
    ESP32_SEND_ERROR,
    ESP32_SEND_TIMEOUT
} Esp32SendStatus;

typedef enum {
    ESP32_RESPONSE_PENDING,
    ESP32_RESPONSE_OK,
    ESP32_RESPONSE_ERROR,
    ESP32_RESPONSE_TIMEOUT,
    ESP32_RESPONSE_OVERFLOW
} Esp32ResponseStatus;

typedef enum {
    ESP32_TASK_STARTED,
    ESP32_TASK_BUSY,
    ESP32_TASK_REJECTED,
} Esp32TaskStatus;

typedef struct {
    SerialModem *modem;
    Esp32State state;
    Esp32AtState at_state;

    Esp32SendStatus send_status;

    const uint8_t *bin_payload;
    uint16_t bin_payload_length;
    uint8_t cip_send_buffer[32];

    uint16_t response_length;
    Esp32ResponseStatus response_status;
    uint8_t response_buffer[ESP32_AT_BUFFER_SIZE];
} Esp32;

bool esp32_init(Esp32 *esp32, SerialModem *modem);
void esp32_tick(Esp32 *esp32);

Esp32TaskStatus esp32_send_at_command(Esp32 *esp32, uint8_t *command, uint16_t length);

/**
 * Returns on of the following:
 *      - ESP32_STATUS_OK - send scheduled
 *      - ESP32_STATUS_PENDING - failed to shedule send
 *      - ESP32_STATUS_INVALID_ARG - invalid argument
 *      - ESP32_STATUS_INVALID_STATE - esp32 is in invalid state
 */
Esp32TaskStatus esp32_send_binary(Esp32 *esp32, uint8_t *payload, uint16_t length);

/**
 * The only possible send_status values are: 
 *      - ESP32_STATUS_OK
 *      - ESP32_STATUS_PENDING
 *      - ESP32_STATUS_TIMEOUT
 *      - ESP32_STATUS_UNAVAILABLE
 */
bool esp32_is_send_complete(const Esp32 *esp32, Esp32SendStatus *send_status);
bool esp32_is_response_ready(const Esp32 *esp32, Esp32ResponseStatus *response_status);

/**
 * Returns response and response_length if esp32 is in ESP32_AT_RESPONSE_READY state. It does not schedule receive response.
 * Possible return status values are:
 *      - ESP32_STATUS_TIMEOUT
 *      - ESP32_STATUS_OVERFLOW
 *      - ESP32_STATUS_OK
 *      - ESP32_STATUS_ERROR
 *
 * If respone is not ready ESP32_STATUS_PENDING is returned.
 * 
 * If input args are invalid ESP32_STATUS_INVALID_ARG is returned.
 * If esp32 is in invalid state ESP32_STATUS_INVALID_STATE is returned.
 * If receive at response was never scheduled ESP32_STATUS_UNAVAILABLE is returned.
 */
Esp32TaskStatus esp32_receive_at_response(Esp32 *esp32);
Esp32TaskStatus esp32_receive_bin_response(Esp32 *esp32);

bool esp32_get_response(Esp32 *esp32, uint8_t **response, uint16_t *response_length);

/**
 * Resets esp32 from ESP32_AT_RESPONSE_READY state to ESP32_AT_IDLE.
 */
void esp32_clear_at_response(Esp32 *esp32);

const char *esp32_status_str(Esp32Status status);

#endif // ESP32_H
