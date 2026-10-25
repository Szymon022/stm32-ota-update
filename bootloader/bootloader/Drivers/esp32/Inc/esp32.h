#ifndef ESP32_H
#define ESP32_H

#include <stdint.h>
#include "uart_types.h"
#define ESP32_MAX_BUFFER_SIZE (256U)

typedef enum {
    ESP32_IDLE,
    ESP32_SENDING,
    ESP32_RECEIVING,

    // send binary states
    ESP32_INIT_BIN_SEND,             // send AT+CIPSEND=x
    ESP32_WAITING_FOR_PROMPT,        // wait for > return
    ESP32_SENDING_BIN,               // send binary data
    ESP32_RECEIVING_BIN_SEND_STATUS, // receive CIPSEND status
} Esp32State;

typedef enum {
    RX_TEXT,
    RX_IPD_LENGTH,
    RX_IPD_DATA,
} Esp32RxMode;

typedef enum {
    ESP32_OK,
    ESP32_ERROR,
    ESP32_TIMEOUT,
    ESP32_OVERFLOW
} Esp32Status;

typedef enum {
    ESP32_WIFI_DISCONNECTED,
    ESP32_WIFI_CONNECTED,
    ESP32_TCP_CONNECTED,
    ESP32_TCP_DISCONNECTED
} Esp32NetworkEvent;

typedef enum {
    ESP32_TASK_STARTED,
    ESP32_TASK_BUSY,
    ESP32_TASK_REJECTED,
} Esp32TaskStatus;

typedef void (*Esp32AtCallback)(Esp32Status status, uint8_t *data, uint16_t length, void *context);
typedef void (*Esp32IpdCallback)(uint8_t *data, uint16_t length, void *context);
typedef void (*Esp32NetworkEventCallback)(Esp32NetworkEvent event, void *context);

typedef struct {
    Uart *uart;
    Esp32State state;

    Esp32IpdCallback ipd_callback;
    void *context;
    Esp32NetworkEventCallback network_callback;

    Esp32AtCallback at_callback;

    uint8_t send_buffer[ESP32_MAX_BUFFER_SIZE];
    uint16_t send_length;
    uint16_t total_send;
    uint32_t timeout_ms;

    uint32_t last_uart_activity_ms;

    uint8_t cip_send_buffer[32];
    uint16_t cip_send_length;
    uint16_t cip_total_send;

    Esp32RxMode rx_mode;
    uint16_t ipd_length;
    uint16_t ipd_remaining;

    uint8_t response_buffer[ESP32_MAX_BUFFER_SIZE];
    uint16_t response_length;
} Esp32;


/**
 * Initializes Esp32 struct.
 *
 * @return if initialized
 */
bool esp32_init(Esp32 *esp32, Uart *uart, Esp32IpdCallback ipd_callback, Esp32NetworkEventCallback network_callback, void *context);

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
Esp32TaskStatus esp32_send_at_command_async(Esp32 *esp32, uint8_t *command, uint16_t length, Esp32AtCallback callback, uint32_t timeout_ms);

/**
 * Schedules send binary data.
 *
 * @return status of scheduled task. 
 *      - ESP32_TASK_STARTED - if task was scheduled
 *      - ESP32_TASK_BUSY - if task not scheduled because esp32 is busy
 *      - ESP32_TASK_REJECTED - if task not scheduled because params or esp32 state incorrect
 */
Esp32TaskStatus esp32_send_binary_async(Esp32 *esp32, uint8_t *payload, uint16_t length, Esp32AtCallback callback, uint32_t timeout_ms);

void esp32_reset_rx(Esp32 *esp32);

#endif // ESP32_H
