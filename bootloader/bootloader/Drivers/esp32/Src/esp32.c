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
        // length - 1 to be able to put \0 at the end
        uint16_t received_bytes = uart_read(esp32->uart, esp32->rx_bytes, esp32->rx_bytes_to_read - 1);
        esp32->rx_bytes[esp32->rx_bytes_to_read - 1] = '\0';
        esp32->rx_bytes_to_read -= received_bytes;
        esp32->rx_bytes_read += received_bytes;

        // last char is \0, so stop reading there
        if(esp32->rx_bytes_to_read == 1) {
            esp32->state = ESP32_STATE_IDLE;
            esp32->rx_bytes = NULL;
            esp32->rx_bytes_to_read = 0;
        } else {
            esp32->rx_bytes = &esp32->rx_bytes[received_bytes];
        }

        break;

    default:
    }
}

Esp32RequestStatus esp32_send(Esp32 *esp32, const uint8_t *cmd, const uint16_t length) {
    if(esp32 == NULL || cmd == NULL || length == 0) return ESP32_REQUEST_STATUS_ERROR;

    if(esp32->state != ESP32_STATE_IDLE) return ESP32_REQUEST_STATUS_BUSY;

    esp32->tx_bytes = cmd;
    esp32->tx_bytes_remaining = length;
    esp32->state = ESP32_STATE_TX_ONGOING;

    return ESP32_REQUEST_STATUS_ENQUEUED;
}


Esp32RequestStatus esp32_receive(Esp32 *esp32, uint8_t *response, const uint16_t length) {
    if(esp32 == NULL || response == NULL || length == 0) return ESP32_REQUEST_STATUS_ERROR;

    if(esp32->state != ESP32_STATE_IDLE) return ESP32_REQUEST_STATUS_BUSY;

    esp32->rx_bytes = response;
    esp32->rx_bytes_read = 0;
    esp32->rx_bytes_to_read = length;
    esp32->state = ESP32_STATE_RX_ONGOING;

    return ESP32_REQUEST_STATUS_ENQUEUED;
}

bool esp32_is_response_available(const Esp32 *esp32, uint16_t *response_length) {
    if(esp32 == NULL || response_length == NULL) return false;
    if(esp32->state != ESP32_STATE_IDLE) return false;

    if(esp32->rx_bytes_read > 0) {
        *response_length = esp32->rx_bytes_read;
        return true;
    }
    return false;
}
