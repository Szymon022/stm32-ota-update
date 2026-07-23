#ifndef ESP32_H
#define ESP32_H

#include "uart.h"

typedef enum {
    ESP32_STATE_IDLE,
    ESP32_STATE_TX_ONGOING,
    ESP32_STATE_RX_ONGOING
} Esp32State;

typedef enum {
    ESP32_TASK_STARTED,
    ESP32_TASK_BUSY,
    ESP32_TASK_REJECTED
} Esp32TaskStatus;

typedef enum {
    ESP32_SEND_PENDING,
    ESP32_SEND_TIMEOUT,
    ESP32_SEND_OK
} Esp32SendStatus;

typedef enum {
    ESP32_RESPONSE_PENDING,
    ESP32_RESPONSE_TIMEOUT,
    ESP32_RESPONSE_OVERFLOW,
    ESP32_RESPONSE_ERROR, 
    ESP32_RESPONSE_OK
} Esp32ResponseStatus;

typedef struct {
    Uart *uart;
    Esp32State state;
    uint32_t last_activity_timestamp;

    const uint8_t *tx_bytes;
    uint16_t tx_bytes_remaining;
    Esp32SendStatus send_status;

    uint8_t *rx_bytes;
    uint8_t *rx_bytes_head;
    uint16_t rx_bytes_read;
    uint16_t rx_bytes_to_read;
    Esp32ResponseStatus response_status;
} Esp32;

bool esp32_init(Esp32 *esp32, Uart *uart);

void esp32_tick(Esp32 *esp32);
Esp32TaskStatus esp32_send(Esp32 *esp32, const uint8_t *cmd, const uint16_t length);
Esp32TaskStatus esp32_receive(Esp32 *esp32, uint8_t *response, const uint16_t length);
bool esp32_is_send_complete(const Esp32 *esp32, Esp32SendStatus *status);
bool esp32_is_response_available(const Esp32 *esp32, uint16_t *response_length, Esp32ResponseStatus *status);

#endif // ESP32_H
