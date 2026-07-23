#include "esp32.h"

#define OK_RESPONSE "OK\r\n"
#define ERROR_RESPONSE "ERROR\r\n"
#define ESP32_TIMEOUT_MS (5000U)

bool esp32_init(Esp32 *esp32, Uart *uart) {
    if(esp32 == NULL || uart == NULL) {
        return false;
    }

    esp32->uart = uart;
    esp32->state = ESP32_STATE_IDLE;

    esp32->tx_bytes = NULL;
    esp32->tx_bytes_remaining = 0;
    esp32->send_status = ESP32_SEND_PENDING;

    esp32->rx_bytes = NULL;
    esp32->rx_bytes_head = NULL;
    esp32->rx_bytes_to_read = 0;
    esp32->rx_bytes_read = 0;
    esp32->response_status = ESP32_RESPONSE_PENDING;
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
        return ESP32_RESPONSE_PENDING;
    }

}

void esp32_tick(Esp32 *esp32) {

    uint32_t current_time = HAL_GetTick();

    switch (esp32->state) {
    case ESP32_STATE_IDLE:
        break;

    case ESP32_STATE_TX_ONGOING:
        uint16_t send_bytes = uart_write(esp32->uart, esp32->tx_bytes, esp32->tx_bytes_remaining);

        if(send_bytes > 0) {
            esp32->last_activity_timestamp = current_time;
        } else if(current_time - esp32->last_activity_timestamp > ESP32_TIMEOUT_MS) {
            esp32->state = ESP32_STATE_IDLE;
            esp32->send_status = ESP32_SEND_TIMEOUT;
            esp32->tx_bytes = NULL;
            esp32->tx_bytes_remaining = 0;
            break;
        }

        esp32->tx_bytes_remaining -= send_bytes;

        if(esp32->tx_bytes_remaining == 0) {
            esp32->state = ESP32_STATE_IDLE;
            esp32->tx_bytes = NULL;
            esp32->tx_bytes_remaining = 0;
            esp32->send_status = ESP32_SEND_OK;
        } else {
            esp32->tx_bytes = &esp32->tx_bytes[send_bytes];
        }

        break;

    case ESP32_STATE_RX_ONGOING:
        // length - 1 to put \0 at the end
        uint16_t received_bytes = uart_read(esp32->uart, esp32->rx_bytes, esp32->rx_bytes_to_read - 1);
        
        if(received_bytes > 0) {
            esp32->last_activity_timestamp = current_time;
        } else if(current_time - esp32->last_activity_timestamp > ESP32_TIMEOUT_MS) {
            esp32->state = ESP32_STATE_IDLE;
            esp32->response_status = ESP32_RESPONSE_TIMEOUT;
            esp32->rx_bytes = NULL;
            esp32->rx_bytes_head = NULL;
            esp32->rx_bytes_to_read = 0;
            esp32->rx_bytes_read = 0;
            break;
        }

        esp32->rx_bytes[received_bytes] = '\0';
        esp32->rx_bytes_to_read -= received_bytes;
        esp32->rx_bytes_read += received_bytes;

        if(has_status_message(esp32->rx_bytes_head, esp32->rx_bytes_read)) {
            esp32->state = ESP32_STATE_IDLE;
            esp32->response_status = get_response_status(esp32->rx_bytes_head, esp32->rx_bytes_read);
            esp32->rx_bytes = NULL;
            esp32->rx_bytes_head = NULL;
            esp32->rx_bytes_to_read = 0;
        } else if(esp32->rx_bytes_to_read == 1) { // last char is \0, so stop reading there
            esp32->state = ESP32_STATE_IDLE;
            esp32->response_status = ESP32_RESPONSE_OVERFLOW;
            esp32->rx_bytes = NULL;
            esp32->rx_bytes_head = NULL;
            esp32->rx_bytes_to_read = 0;
        } else {
            esp32->rx_bytes = &esp32->rx_bytes[received_bytes];
        }

        break;

    default:
    }
}

Esp32TaskStatus esp32_send(Esp32 *esp32, const uint8_t *cmd, const uint16_t length) {
    if(esp32 == NULL || cmd == NULL || length == 0) return ESP32_TASK_REJECTED;

    if(esp32->state != ESP32_STATE_IDLE) return ESP32_TASK_BUSY;

    uart_flush(esp32->uart);

    esp32->last_activity_timestamp = HAL_GetTick();
    esp32->tx_bytes = cmd;
    esp32->tx_bytes_remaining = length;
    esp32->state = ESP32_STATE_TX_ONGOING;
    esp32->send_status = ESP32_SEND_PENDING;

    return ESP32_TASK_STARTED;
}


Esp32TaskStatus esp32_receive(Esp32 *esp32, uint8_t *response, const uint16_t length) {
    if(esp32 == NULL || response == NULL || length == 0) return ESP32_TASK_REJECTED;

    if(esp32->state != ESP32_STATE_IDLE) return ESP32_TASK_BUSY;

    esp32->last_activity_timestamp = HAL_GetTick();
    esp32->rx_bytes = response;
    esp32->rx_bytes_head = esp32->rx_bytes;
    esp32->rx_bytes_read = 0;
    esp32->rx_bytes_to_read = length;
    esp32->response_status = ESP32_RESPONSE_PENDING;
    esp32->state = ESP32_STATE_RX_ONGOING;

    return ESP32_TASK_STARTED;
}

bool esp32_is_send_complete(const Esp32 *esp32, Esp32SendStatus *status) {
    if(esp32 == NULL) return false;
    if(esp32->state != ESP32_STATE_IDLE) return false;

    if(esp32->send_status == ESP32_SEND_PENDING) return false;

    if(status != NULL) {
        *status = esp32->send_status;
    }

    return true;
}

bool esp32_is_response_available(const Esp32 *esp32, uint16_t *response_length, Esp32ResponseStatus *status) {
    if(esp32 == NULL) return false;
    if(esp32->state != ESP32_STATE_IDLE) return false;
    if(esp32->response_status == ESP32_RESPONSE_PENDING) return false;

    if(status != NULL) {
        *status = esp32->response_status;
    }
    if(response_length != NULL) {
        *response_length = esp32->rx_bytes_read;
    }

    return true;
}
