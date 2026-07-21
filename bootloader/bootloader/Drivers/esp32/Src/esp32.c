#include "esp32.h"

bool esp32_init(Esp32 *esp32, Uart *uart) {
    if(esp32 == NULL || uart == NULL) {
        return false;
    }

    esp32->uart = uart;
    esp32->state = ESP32_STATE_IDLE;
    esp32->tx_bytes = NULL;
    esp32->tx_bytes_remaining = 0;
    return true;
}

void esp32_tick(Esp32 *esp32) {
    switch (esp32->state) {
    case ESP32_STATE_IDLE:
        break;

    case ESP32_STATE_TX_ONGOING:
        uint16_t send_bytes = uart_write(esp32->uart, esp32->tx_bytes, esp32->tx_bytes_remaining);
        esp32->tx_bytes_remaining -= send_bytes;

        if(esp32->tx_bytes_remaining == 0) {
            esp32->state = ESP32_STATE_IDLE;
            esp32->tx_bytes = NULL;
            esp32->tx_bytes_remaining = 0;
        } else {
            esp32->tx_bytes = &esp32->tx_bytes[send_bytes];
        }

        break;

    case ESP32_STATE_RX_ONGOING:
        break;

    default:
    }
}

Esp32CommandResult esp32_send_command(Esp32 *esp32, const uint8_t *cmd, const uint16_t length) {
    if(esp32 == NULL || cmd == NULL || length == NULL) return ESP32_COMMAND_ERROR;

    if(esp32->state != ESP32_STATE_IDLE) return ESP32_COMMAND_BUSY;

    esp32->tx_bytes = cmd;
    esp32->tx_bytes_remaining = length;
    esp32->state = ESP32_STATE_TX_ONGOING;

    return ESP32_COMMAND_ENQUEUED;
}
