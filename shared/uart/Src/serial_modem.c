#include "serial_modem.h"

#define OK_RESPONSE "OK\r\n"
#define ERROR_RESPONSE "ERROR\r\n"
#define SERIAL_MODEM_TIMEOUT_MS (5000U)

bool serial_modem_init(SerialModem *modem, Uart *uart) {
    if(modem == NULL || uart == NULL) {
        return false;
    }

    modem->uart = uart;
    modem->state = SERIAL_MODEM_STATE_IDLE;

    modem->tx_bytes = NULL;
    modem->tx_bytes_remaining = 0;
    modem->send_status = SERIAL_MODEM_SEND_PENDING;

    modem->rx_bytes = NULL;
    modem->rx_bytes_head = NULL;
    modem->rx_bytes_to_read = 0;
    modem->rx_bytes_read = 0;
    modem->response_status = SERIAL_MODEM_RESPONSE_PENDING;
    return true;
}

static bool has_status_message(const uint8_t *data, const int16_t length) {
    const char *heystack = (char *)data;

    if(strstr(heystack, OK_RESPONSE) != NULL || strstr(heystack, ERROR_RESPONSE) != NULL) {
        return true;
    }

    return false;
}

static SerialModemResponseStatus get_response_status(const uint8_t *data, const uint16_t length) {
    const char *heystack = (char *)data;

    if(strstr(heystack, OK_RESPONSE) != NULL) {
        return SERIAL_MODEM_RESPONSE_OK;
    } else if(strstr(heystack, ERROR_RESPONSE) != NULL) {
        return SERIAL_MODEM_RESPONSE_ERROR;
    } else {
        return SERIAL_MODEM_RESPONSE_PENDING;
    }

}

void serial_modem_tick(SerialModem *modem) {

    uint32_t current_time = HAL_GetTick();

    switch (modem->state) {
    case SERIAL_MODEM_STATE_IDLE:
        break;

    case SERIAL_MODEM_STATE_TX_ONGOING:
        uint16_t send_bytes = uart_write(modem->uart, modem->tx_bytes, modem->tx_bytes_remaining);

        if(send_bytes > 0) {
            modem->last_activity_timestamp = current_time;
        } else if(current_time - modem->last_activity_timestamp > SERIAL_MODEM_TIMEOUT_MS) {
            modem->state = SERIAL_MODEM_STATE_IDLE;
            modem->send_status = SERIAL_MODEM_SEND_TIMEOUT;
            modem->tx_bytes = NULL;
            modem->tx_bytes_remaining = 0;
            break;
        }

        modem->tx_bytes_remaining -= send_bytes;

        if(modem->tx_bytes_remaining == 0) {
            modem->state = SERIAL_MODEM_STATE_IDLE;
            modem->tx_bytes = NULL;
            modem->tx_bytes_remaining = 0;
            modem->send_status = SERIAL_MODEM_SEND_OK;
        } else {
            modem->tx_bytes = &modem->tx_bytes[send_bytes];
        }

        break;

    case SERIAL_MODEM_STATE_RX_ONGOING:
        // length - 1 to put \0 at the end
        uint16_t received_bytes = uart_read(modem->uart, modem->rx_bytes, modem->rx_bytes_to_read - 1);
        
        if(received_bytes > 0) {
            modem->last_activity_timestamp = current_time;
        } else if(current_time - modem->last_activity_timestamp > SERIAL_MODEM_TIMEOUT_MS) {
            modem->state = SERIAL_MODEM_STATE_IDLE;
            modem->response_status = SERIAL_MODEM_RESPONSE_TIMEOUT;
            modem->rx_bytes = NULL;
            modem->rx_bytes_head = NULL;
            modem->rx_bytes_to_read = 0;
            modem->rx_bytes_read = 0;
            break;
        }

        modem->rx_bytes[received_bytes] = '\0';
        modem->rx_bytes_to_read -= received_bytes;
        modem->rx_bytes_read += received_bytes;

        if(has_status_message(modem->rx_bytes_head, modem->rx_bytes_read)) {
            modem->state = SERIAL_MODEM_STATE_IDLE;
            modem->response_status = get_response_status(modem->rx_bytes_head, modem->rx_bytes_read);
            modem->rx_bytes = NULL;
            modem->rx_bytes_head = NULL;
            modem->rx_bytes_to_read = 0;
        } else if(modem->rx_bytes_to_read == 1) { // last char is \0, so stop reading there
            modem->state = SERIAL_MODEM_STATE_IDLE;
            modem->response_status = SERIAL_MODEM_RESPONSE_OVERFLOW;
            modem->rx_bytes = NULL;
            modem->rx_bytes_head = NULL;
            modem->rx_bytes_to_read = 0;
        } else {
            modem->rx_bytes = &modem->rx_bytes[received_bytes];
        }

        break;

    default:
    }
}

SerialModemTaskStatus serial_modem_send(SerialModem *modem, const uint8_t *cmd, const uint16_t length) {
    if(modem == NULL || cmd == NULL || length == 0) return SERIAL_MODEM_TASK_REJECTED;

    if(modem->state != SERIAL_MODEM_STATE_IDLE) return SERIAL_MODEM_TASK_BUSY;

    uart_flush(modem->uart);

    modem->last_activity_timestamp = HAL_GetTick();
    modem->tx_bytes = cmd;
    modem->tx_bytes_remaining = length;
    modem->state = SERIAL_MODEM_STATE_TX_ONGOING;
    modem->send_status = SERIAL_MODEM_SEND_PENDING;

    return SERIAL_MODEM_TASK_STARTED;
}


SerialModemTaskStatus serial_modem_receive(SerialModem *modem, uint8_t *response, const uint16_t length) {
    if(modem == NULL || response == NULL || length == 0) return SERIAL_MODEM_TASK_REJECTED;

    if(modem->state != SERIAL_MODEM_STATE_IDLE) return SERIAL_MODEM_TASK_BUSY;

    modem->last_activity_timestamp = HAL_GetTick();
    modem->rx_bytes = response;
    modem->rx_bytes_head = modem->rx_bytes;
    modem->rx_bytes_read = 0;
    modem->rx_bytes_to_read = length;
    modem->response_status = SERIAL_MODEM_RESPONSE_PENDING;
    modem->state = SERIAL_MODEM_STATE_RX_ONGOING;

    return SERIAL_MODEM_TASK_STARTED;
}

bool serial_modem_is_send_complete(const SerialModem *modem, SerialModemSendStatus *status) {
    if(modem == NULL) return false;
    if(modem->state != SERIAL_MODEM_STATE_IDLE) return false;

    if(modem->send_status == SERIAL_MODEM_SEND_PENDING) return false;

    if(status != NULL) {
        *status = modem->send_status;
    }

    return true;
}

bool serial_modem_is_response_available(const SerialModem *modem, uint16_t *response_length, SerialModemResponseStatus *status) {
    if(modem == NULL) return false;
    if(modem->state != SERIAL_MODEM_STATE_IDLE) return false;
    if(modem->response_status == SERIAL_MODEM_RESPONSE_PENDING) return false;

    if(status != NULL) {
        *status = modem->response_status;
    }
    if(response_length != NULL) {
        *response_length = modem->rx_bytes_read;
    }

    return true;
}
