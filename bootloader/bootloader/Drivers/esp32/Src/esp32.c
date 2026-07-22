#include "esp32.h"

#define OK_RESPONSE "OK\r\n"
#define ERROR_RESPONSE "ERROR\r\n"

bool esp32_init(Esp32 *esp32, Uart *uart) {
    if(esp32 == NULL || uart == NULL) {
        return false;
    }

    esp32->uart = uart;
    esp32->state = ESP32_STATE_IDLE;
    esp32->tx_bytes = NULL;
    esp32->tx_bytes_remaining = 0;

    esp32->rx_bytes = NULL;
    esp32->rx_bytes_head = NULL;
    esp32->rx_bytes_to_read = 0;
    esp32->rx_bytes_read = 0;

    esp32->response_status = ESP32_RESPONSE_UNAVAILABLE;
    return true;
}

static bool has_status_message(const uint8_t *data, const int16_t length) {
    const char *heystack = (char *)data;

    if(strstr(heystack, OK_RESPONSE) != NULL || strstr(heystack, ERROR_RESPONSE) != NULL) {
        return true;
    }

    return false;
}

static Esp32ResponseStatus get_response_status(const uint8_t *data, const uint16_t length) {
    const char *heystack = (char *)data;

    if(strstr(heystack, OK_RESPONSE) != NULL) {
        return ESP32_RESPONSE_OK;
    } else if(strstr(heystack, ERROR_RESPONSE) != NULL) {
        return ESP32_RESPONSE_ERROR;
    } else {
        return ESP32_RESPONSE_UNAVAILABLE;
    }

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
        // length - 1 to put \0 at the end
        uint16_t received_bytes = uart_read(esp32->uart, esp32->rx_bytes, esp32->rx_bytes_to_read - 1);
        esp32->rx_bytes[received_bytes] = '\0';
        esp32->rx_bytes_to_read -= received_bytes;
        esp32->rx_bytes_read += received_bytes;

        if(has_status_message(esp32->rx_bytes_head, esp32->rx_bytes_read)) {
            esp32->state = ESP32_STATE_IDLE;
            esp32->rx_bytes = NULL;
            esp32->rx_bytes_to_read = 0;
            esp32->response_status = get_response_status(esp32->rx_bytes_head, esp32->rx_bytes_read);
        } else if(esp32->rx_bytes_to_read == 1) { // last char is \0, so stop reading there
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

    uart_flush(esp32->uart);

    esp32->tx_bytes = cmd;
    esp32->tx_bytes_remaining = length;
    esp32->state = ESP32_STATE_TX_ONGOING;

    return ESP32_REQUEST_STATUS_ENQUEUED;
}


Esp32RequestStatus esp32_receive(Esp32 *esp32, uint8_t *response, const uint16_t length) {
    if(esp32 == NULL || response == NULL || length == 0) return ESP32_REQUEST_STATUS_ERROR;

    if(esp32->state != ESP32_STATE_IDLE) return ESP32_REQUEST_STATUS_BUSY;

    esp32->rx_bytes = response;
    esp32->rx_bytes_head = esp32->rx_bytes;
    esp32->rx_bytes_read = 0;
    esp32->rx_bytes_to_read = length;
    esp32->response_status = ESP32_RESPONSE_UNAVAILABLE;
    esp32->state = ESP32_STATE_RX_ONGOING;

    return ESP32_REQUEST_STATUS_ENQUEUED;
}

bool esp32_is_response_available(const Esp32 *esp32, uint16_t *response_length, Esp32ResponseStatus *status) {
    if(esp32 == NULL || response_length == NULL) return false;
    if(esp32->state != ESP32_STATE_IDLE) return false;

    if(esp32->rx_bytes_read > 0) {
        *response_length = esp32->rx_bytes_read;
        if(status != NULL) {
            *status = esp32->response_status;
        }
        return true;
    }
    return false;
}
