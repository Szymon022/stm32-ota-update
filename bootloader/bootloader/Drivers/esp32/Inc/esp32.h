#ifndef ESP32_H
#define ESP32_H

#include <stdint.h>
#define ESP32_MAX_BUFFER_SIZE (256U)

#include "serial_modem.h"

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
    Uart *uart;
    Esp32AtState at_state;

    uint8_t send_buffer[ESP32_MAX_BUFFER_SIZE];
    uint16_t send_length;
    uint16_t total_send;
    Esp32SendStatus send_status;
    uint32_t send_timeout_ms;

    uint32_t last_actitivity_ms;

    const uint8_t *bin_payload;
    uint16_t bin_payload_length;
    uint8_t cip_send_buffer[32];
    uint16_t cip_send_length;
    uint16_t cip_total_send;

    uint8_t response_buffer[ESP32_MAX_BUFFER_SIZE];
    uint16_t response_length;
    Esp32ResponseStatus response_status;
    uint32_t response_timeout_ms;
} Esp32;


/**
 * Initializes Esp32 struct.
 *
 * @return if initialized
 */
bool esp32_init(Esp32 *esp32, Uart *uart);

/**
 * Ticker for Esp32 instance.
 */
void esp32_tick(Esp32 *esp32);

/**
 * Schedules AT command send.
 *
 * @return status of scheduled task. 
 *      - ESP32_TASK_STARTED - if task was scheduled
 *      - ESP32_TASK_BUSY - if task not scheduled because esp32 is busy
 *      - ESP32_TASK_REJECTED - if task not scheduled because params or esp32 state incorrect
 */
Esp32TaskStatus esp32_send_at_command(Esp32 *esp32, uint8_t *command, uint16_t length, uint32_t timeout_ms);

/**
 * Scheduled send binary data.
 *
 * @return status of scheduled task. 
 *      - ESP32_TASK_STARTED - if task was scheduled
 *      - ESP32_TASK_BUSY - if task not scheduled because esp32 is busy
 *      - ESP32_TASK_REJECTED - if task not scheduled because params or esp32 state incorrect
 */
Esp32TaskStatus esp32_send_binary(Esp32 *esp32, uint8_t *payload, uint16_t length, uint32_t timeout_ms);

/**
 * Checks if send is completed. If send completed returns its send status.
 *
 * @param send_status - returns send status if send completed.
 *
 * @return if send is completed
 */
bool esp32_is_send_complete(const Esp32 *esp32, Esp32SendStatus *send_status);

/**
 * Checks if response is ready. If response is ready returns its status.
 *
 * @param response_status - return response status if response is ready.
 *
 * @return if response is ready
 */
bool esp32_is_response_ready(const Esp32 *esp32, Esp32ResponseStatus *response_status);

/**
 * Schedules reception of at command response.
 *
 * @return status of scheduled task. 
 *      - ESP32_TASK_STARTED - if task was scheduled
 *      - ESP32_TASK_BUSY - if task not scheduled because esp32 is busy
 *      - ESP32_TASK_REJECTED - if task not scheduled because params or esp32 state incorrect
 */
Esp32TaskStatus esp32_receive_at_response(Esp32 *esp32, uint32_t timeout_ms);

/**
 * Schedules reception of bin send response.
 *
 * @return status of scheduled task. 
 *      - ESP32_TASK_STARTED - if task was scheduled
 *      - ESP32_TASK_BUSY - if task not scheduled because esp32 is busy
 *      - ESP32_TASK_REJECTED - if task not scheduled because params or esp32 state incorrect
 */
Esp32TaskStatus esp32_receive_bin_response(Esp32 *esp32);

/**
 * Returns response if available.
 *
 * @param buffer - buffer where the response will be copied into
 * @param max_length - length of the provided destination buffer
 * @param response_length - length of response buffer if response available
 */
bool esp32_get_response(Esp32 *esp32, uint8_t *buffer, uint16_t max_length, uint16_t *response_length);

#endif // ESP32_H
