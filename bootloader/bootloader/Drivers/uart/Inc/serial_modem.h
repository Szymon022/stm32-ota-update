#ifndef SERIAL_SERIAL_MODEM_H
#define SERIAL_SERIAL_MODEM_H

#include "uart_types.h"

typedef enum {
    SERIAL_MODEM_STATE_IDLE,
    SERIAL_MODEM_STATE_TX_ONGOING,
    SERIAL_MODEM_STATE_RX_ONGOING
} SerialModemState;

typedef enum {
    SERIAL_MODEM_TASK_STARTED,
    SERIAL_MODEM_TASK_BUSY,
    SERIAL_MODEM_TASK_REJECTED
} SerialModemTaskStatus;

typedef enum {
    SERIAL_MODEM_SEND_PENDING,
    SERIAL_MODEM_SEND_TIMEOUT,
    SERIAL_MODEM_SEND_OK
} SerialModemSendStatus;

typedef enum {
    SERIAL_MODEM_RESPONSE_PENDING,
    SERIAL_MODEM_RESPONSE_TIMEOUT,
    SERIAL_MODEM_RESPONSE_OVERFLOW,
    SERIAL_MODEM_RESPONSE_ERROR, 
    SERIAL_MODEM_RESPONSE_OK
} SerialModemResponseStatus;

typedef bool (*ResponseStatusParser)(const uint8_t *response, const uint16_t length, SerialModemResponseStatus *status);

typedef struct {
    Uart *uart;
    SerialModemState state;
    uint32_t last_activity_timestamp;

    const uint8_t *tx_bytes;
    uint16_t tx_bytes_remaining;
    SerialModemSendStatus send_status;

    uint8_t *rx_bytes;
    uint8_t *rx_bytes_head;
    uint16_t rx_bytes_read;
    uint16_t rx_bytes_to_read;
    SerialModemResponseStatus response_status;
    ResponseStatusParser response_status_parser;
} SerialModem;


bool serial_modem_init(SerialModem *modem, Uart *uart);
void serial_modem_tick(SerialModem *modem);
SerialModemTaskStatus serial_modem_send(SerialModem *modem, const uint8_t *cmd, const uint16_t length);
SerialModemTaskStatus serial_modem_receive(SerialModem *modem, uint8_t *response, const uint16_t length, ResponseStatusParser parser);
bool serial_modem_is_send_complete(const SerialModem *modem, SerialModemSendStatus *status);

/**
 * Returns true if response is available. If it is, response_length and status are returned.
 * status field might be one of the following:
 *      - SERIAL_MODEM_RESPONSE_TIMEOUT,
 *      - SERIAL_MODEM_RESPONSE_OVERFLOW,
 *      - SERIAL_MODEM_RESPONSE_ERROR, 
 *      - SERIAL_MODEM_RESPONSE_OK
 */
bool serial_modem_is_response_available(const SerialModem *modem, uint16_t *response_length, SerialModemResponseStatus *status);

#endif // SERIAL_SERIAL_MODEM_H
