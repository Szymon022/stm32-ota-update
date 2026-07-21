#ifndef ESP32_H
#define ESP32_H

#include "uart.h"

typedef enum {
    ESP32_STATE_IDLE,
    ESP32_STATE_TX_ONGOING,
    ESP32_STATE_RX_ONGOING
} Esp32State;

typedef enum {
    ESP32_COMMAND_ENQUEUED,
    ESP32_COMMAND_BUSY,
    ESP32_COMMAND_ERROR
} Esp32CommandResult;

typedef struct {
    Uart *uart;
    Esp32State state;

    const uint8_t *tx_bytes;
    uint16_t tx_bytes_remaining;
} Esp32;

bool esp32_init(Esp32 *esp32, Uart *uart);

void esp32_tick(Esp32 *esp32);
Esp32CommandResult esp32_send_command(Esp32 *esp32, const uint8_t *cmd, const uint16_t length);

#endif // ESP32_H
