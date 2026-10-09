#ifndef SERIAL_SERIAL_MODEM_H
#define SERIAL_SERIAL_MODEM_H

#include "uart_types.h"
#include <stdint.h>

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

/**
 * Function that parses the response received from uart.
 *
 * @param response - bytes received from uart
 * @param length - length of bytes
 * 
 * @param status - status of parsed response
 * @param msg_start_offset - idx of parsed message start in response array
 * @param msg_length - length of parsed message in response array
 *
 * @return if message was successfully parsed
 */
typedef bool (*ResponseStatusParser)(uint8_t *response, uint16_t length, SerialModemResponseStatus *status, uint16_t *msg_start_offset, uint16_t *msg_length);

#define SERIAL_MODEM_RX_BUFFER_SIZE 1024

typedef struct {
    Uart *uart;
    SerialModemState state;
    uint32_t last_activity_timestamp;

    const uint8_t *tx_bytes;
    uint16_t tx_bytes_remaining;
    SerialModemSendStatus send_status;

    uint8_t rx_bytes[SERIAL_MODEM_RX_BUFFER_SIZE];
    uint16_t rx_bytes_read;

    ResponseStatusParser parser;
    uint16_t response_start;
    uint16_t response_length;
    SerialModemResponseStatus response_status;
} SerialModem;


bool serial_modem_init(SerialModem *modem, Uart *uart);
void serial_modem_tick(SerialModem *modem);
SerialModemTaskStatus serial_modem_send(SerialModem *modem, const uint8_t *cmd, const uint16_t length);

/**
 * Start reception of bytes.
 *
 * @param modem - modem
 * @param parser - parses incoming bytes and decides if the bytes contains target data
 *
 * @return task status
 */
SerialModemTaskStatus serial_modem_receive(SerialModem *modem, ResponseStatusParser parser);

bool serial_modem_consume_response(SerialModem *modem, SerialModemResponseStatus *status);
/** 
 * Consumes the response and copies it into buffer.
 */
bool serial_modem_get_and_consume(SerialModem *modem, uint8_t *buffer, uint16_t max_length, uint16_t *length, SerialModemResponseStatus *status);
bool serial_modem_is_send_complete(const SerialModem *modem, SerialModemSendStatus *status);

/**
 * Returns true if response is available.
 * status field might be one of the following:
 *      - SERIAL_MODEM_RESPONSE_TIMEOUT,
 *      - SERIAL_MODEM_RESPONSE_OVERFLOW,
 *      - SERIAL_MODEM_RESPONSE_ERROR, 
 *      - SERIAL_MODEM_RESPONSE_OK
 */
bool serial_modem_is_response_available(const SerialModem *modem);

#endif // SERIAL_SERIAL_MODEM_H
