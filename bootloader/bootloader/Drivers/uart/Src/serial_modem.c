#include "serial_modem.h"
#include "uart.h"
#include <string.h>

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

    modem->rx_bytes_read = 0;

    modem->response_start = 0;
    modem->response_length = 0;
    modem->response_status = SERIAL_MODEM_RESPONSE_PENDING;
    return true;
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
    {
        // length - 1 to put \0 at the end
        uint16_t received_bytes = uart_read(modem->uart, modem->rx_bytes + modem->rx_bytes_read, 1);
        
        if(received_bytes > 0) {
            modem->last_activity_timestamp = current_time;
        } else if(current_time - modem->last_activity_timestamp > SERIAL_MODEM_TIMEOUT_MS) {
            modem->state = SERIAL_MODEM_STATE_IDLE;
            modem->parser = NULL;
            modem->response_start = 0;
            modem->response_length = 0;
            modem->response_status = SERIAL_MODEM_RESPONSE_TIMEOUT;
            break;
        }

        modem->rx_bytes_read += received_bytes;
        modem->rx_bytes[modem->rx_bytes_read] = '\0';

        SerialModemResponseStatus response_status;
        uint16_t msg_start_idx;
        uint16_t msg_length;

        if(modem->parser(modem->rx_bytes, modem->rx_bytes_read, &response_status, &msg_start_idx, &msg_length)) {
            modem->state = SERIAL_MODEM_STATE_IDLE;
            modem->parser = NULL;
            modem->response_start = msg_start_idx;
            modem->response_length = msg_length;
            modem->response_status = response_status;
        } else if(modem->rx_bytes_read == SERIAL_MODEM_RX_BUFFER_SIZE - 1) { // last char is \0, so stop reading there
            modem->state = SERIAL_MODEM_STATE_IDLE;
            modem->parser = NULL;
            modem->response_start = 0;
            modem->response_length = 0;
            modem->response_status = SERIAL_MODEM_RESPONSE_OVERFLOW;
            // idf if i should do this
            modem->rx_bytes_read = 0;

        }

        break;
    }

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

SerialModemTaskStatus serial_modem_receive(SerialModem *modem, ResponseStatusParser parser) {
    if(modem == NULL || parser == NULL) return SERIAL_MODEM_TASK_REJECTED;

    if(modem->state != SERIAL_MODEM_STATE_IDLE) return SERIAL_MODEM_TASK_BUSY;

    modem->last_activity_timestamp = HAL_GetTick();
    modem->response_status = SERIAL_MODEM_RESPONSE_PENDING;
    modem->response_start = 0;
    modem->response_length = 0;
    modem->parser = parser;
    modem->state = SERIAL_MODEM_STATE_RX_ONGOING;

    return SERIAL_MODEM_TASK_STARTED;
}

bool serial_modem_consume_response(SerialModem *modem, SerialModemResponseStatus *status)
{
    if(!serial_modem_is_response_available(modem)) return false;

    uint16_t start = modem->response_start;
    uint16_t response_length = modem->response_length;
    uint8_t *response_start = modem->rx_bytes + start;

    if(status) {
        *status = modem->response_status;
    }
    memmove(response_start, response_start + response_length, SERIAL_MODEM_RX_BUFFER_SIZE - start - response_length);

    modem->rx_bytes_read -= response_length;
    modem->response_start = 0;
    modem->response_length = 0;
    modem->response_status = SERIAL_MODEM_RESPONSE_PENDING;
    return true;
}

bool serial_modem_get_and_consume(SerialModem *modem, uint8_t *buffer, uint16_t max_length, uint16_t *length, SerialModemResponseStatus *status)
{
    if(!serial_modem_is_response_available(modem)) return false;
    if(modem->response_length > max_length) return false;

    uint16_t start = modem->response_start;
    uint16_t response_length = modem->response_length;
    uint8_t *response_start = modem->rx_bytes + start;

    if(buffer && length) {
        memcpy(buffer, response_start, response_length);
        *length = response_length;
    } else if(length) {
        *length = response_length;
    }
    if(status) {
        *status = modem->response_status;
    }
    memmove(response_start, response_start + response_length, SERIAL_MODEM_RX_BUFFER_SIZE - start - response_length);

    modem->rx_bytes_read -= response_length;
    modem->response_start = 0;
    modem->response_length = 0;
    modem->response_status = SERIAL_MODEM_RESPONSE_PENDING;
    return true;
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

bool serial_modem_is_response_available(const SerialModem *modem) {
    if(modem == NULL) return false;
    if(modem->state != SERIAL_MODEM_STATE_IDLE) return false;
    if(modem->response_status == SERIAL_MODEM_RESPONSE_PENDING) {
        return false;
    }
    return true;
}
