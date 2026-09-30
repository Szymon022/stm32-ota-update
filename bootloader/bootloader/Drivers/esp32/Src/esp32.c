#include "esp32.h"
#include "esp32_parsers.h"
#include "serial_modem.h"
#include "stdio.h"
#include "stm32f4xx_hal.h"
#include "uart.h"
#include <string.h>

bool esp32_init(Esp32 *esp32, Uart *uart) 
{
    if(!esp32 || !uart) return false;

    esp32->uart = uart;
    esp32->at_state = ESP32_AT_IDLE;

    esp32->send_length = 0;
    esp32->total_send = 0;
    esp32->send_status = ESP32_SEND_PENDING;

    esp32->response_length = 0;
    esp32->response_status = ESP32_RESPONSE_PENDING;

    esp32->bin_payload = NULL;
    esp32->bin_payload_length = 0;

    return true;
}

static Esp32ResponseStatus serial_response_to_esp32_status(SerialModemResponseStatus status) {
    switch (status) {
        case SERIAL_MODEM_RESPONSE_TIMEOUT:
            return ESP32_RESPONSE_TIMEOUT;
        case SERIAL_MODEM_RESPONSE_OVERFLOW:
            return ESP32_RESPONSE_OVERFLOW;
        case SERIAL_MODEM_RESPONSE_ERROR:
            return ESP32_RESPONSE_ERROR;
        case SERIAL_MODEM_RESPONSE_OK:
            return ESP32_RESPONSE_OK;
        case SERIAL_MODEM_RESPONSE_PENDING:
            return ESP32_RESPONSE_PENDING;
    }

    return ESP32_RESPONSE_PENDING;
}

static Esp32ResponseStatus at_to_response_status(AtStatus status)
{
    switch(status) {
        case AT_OK:
            return ESP32_RESPONSE_OK;
        case AT_ERROR:
            return ESP32_RESPONSE_ERROR;
        default:
            return ESP32_RESPONSE_PENDING;
    }
}

void esp32_tick(Esp32 *esp32) {
    if(!esp32) return;
    uint32_t current_time = HAL_GetTick();

    switch(esp32->at_state) {
        case ESP32_AT_IDLE:
            // wait
            break;

        case ESP32_AT_SENDING:
        {
            uint16_t written = uart_write(esp32->uart, esp32->send_buffer + esp32->total_send, esp32->send_length - esp32->total_send);
            esp32->total_send += written;

            if(written == 0) {
                //check for timeout
                if (current_time - esp32->last_actitivity_ms > esp32->send_timeout_ms) {
                    esp32->send_status = ESP32_SEND_TIMEOUT;
                    esp32->at_state = ESP32_AT_IDLE;
                }
                break;
            }

            if(esp32->send_length == esp32->total_send) {
                //finished sending
                esp32->send_status = ESP32_SEND_OK;
                esp32->at_state = ESP32_AT_IDLE;
                break;
            }
            esp32->last_actitivity_ms = current_time;
            break;
        }

        case ESP32_AT_RECEIVING:
        {
            uint16_t read = uart_read(esp32->uart, esp32->response_buffer + esp32->response_length, 1);
            esp32->response_length += read;

            if(read == 0) {
                if(current_time - esp32->last_actitivity_ms > esp32->response_timeout_ms) {
                    esp32->response_status = ESP32_RESPONSE_TIMEOUT;
                    esp32->at_state = ESP32_AT_IDLE;
                }
                break;
            }

            AtStatus status;
            if(parse_at_status(esp32->response_buffer, esp32->response_length, &status) && status != AT_BUSY) {
                esp32->response_status = status == AT_OK ? ESP32_RESPONSE_OK : ESP32_RESPONSE_ERROR;
                esp32->at_state = ESP32_AT_IDLE;
            } else if(esp32->response_length == ESP32_MAX_BUFFER_SIZE) {
                esp32->response_status = ESP32_RESPONSE_OVERFLOW;
                esp32->at_state = ESP32_AT_IDLE;
            }

            esp32->last_actitivity_ms = HAL_GetTick();
            break;
        }

        case ESP32_AT_INIT_BIN_SEND:
        {
            SerialModemSendStatus status;
            if(!serial_modem_is_send_complete(esp32->modem, &status)){
                break;
            }

            if(status == SERIAL_MODEM_SEND_TIMEOUT) {
                esp32->at_state = ESP32_AT_IDLE;
                esp32->send_status = ESP32_SEND_TIMEOUT;
                break;
            } else if(status == SERIAL_MODEM_SEND_PENDING) {
                break;
            }

            SerialModemTaskStatus receive_status = serial_modem_receive(esp32->modem, parse_prompt_status);

            if(receive_status == SERIAL_MODEM_TASK_STARTED) {
                esp32->at_state = ESP32_AT_WAITING_FOR_PROMPT;
            } else if(receive_status == SERIAL_MODEM_TASK_REJECTED) {
                esp32->at_state = ESP32_AT_IDLE;
                esp32->send_status = ESP32_SEND_ERROR;
            }

            break;
        }

        case ESP32_AT_WAITING_FOR_PROMPT:
        {
            SerialModemResponseStatus status;
            if(!serial_modem_consume_response(esp32->modem, &status)) {
                break;
            }

            esp32->response_length = 0;

            if(status != SERIAL_MODEM_RESPONSE_OK) {
                esp32->at_state = ESP32_AT_IDLE;
                esp32->send_status = ESP32_SEND_ERROR;
                break;
            }

            SerialModemTaskStatus send_status = serial_modem_send(esp32->modem, esp32->bin_payload, esp32->bin_payload_length);

            if(send_status == SERIAL_MODEM_TASK_STARTED) {
                esp32->at_state = ESP32_AT_SENDING_BIN;
                break;
            } else if (send_status == SERIAL_MODEM_TASK_REJECTED) {
                esp32->at_state = ESP32_AT_IDLE;
                esp32->send_status = ESP32_SEND_ERROR;
                break;
            }

            break;
        }

        case ESP32_AT_SENDING_BIN:
        {
            SerialModemSendStatus send_status;
            if(!serial_modem_is_send_complete(esp32->modem, &send_status)) {
                break;
            }

            if(send_status == SERIAL_MODEM_SEND_TIMEOUT) {
                esp32->at_state = ESP32_AT_IDLE;
                esp32->send_status = ESP32_SEND_TIMEOUT;
                break;
            } else if(send_status == SERIAL_MODEM_SEND_PENDING) {
                break;
            }

            SerialModemTaskStatus receive_status = serial_modem_receive(esp32->modem, parse_bin_send_status);

            if(receive_status == SERIAL_MODEM_TASK_STARTED) {
                esp32->at_state = ESP32_AT_RECEIVING_BIN_SEND_STATUS;
            } else if(receive_status == SERIAL_MODEM_TASK_REJECTED) {
                esp32->at_state = ESP32_AT_IDLE;
                esp32->send_status = ESP32_SEND_ERROR;
            }
            break;
        }

        case ESP32_AT_RECEIVING_BIN_SEND_STATUS:
        {
            SerialModemResponseStatus response_status;
            if(!serial_modem_consume_response(esp32->modem, &response_status)) {
                break;
            }

            esp32->response_length = 0;
            esp32->at_state = ESP32_AT_IDLE;

            if(response_status == SERIAL_MODEM_RESPONSE_OK) {
                esp32->send_status = ESP32_SEND_OK;
            } else if(response_status == SERIAL_MODEM_RESPONSE_TIMEOUT) {
                esp32->send_status = ESP32_SEND_TIMEOUT;
            } else {
                esp32->send_status = ESP32_SEND_ERROR;
            }

            break;
        }

        case ESP32_AT_RECEIVING_BIN:
        {
            SerialModemResponseStatus response_status;
            if(!serial_modem_get_and_consume(esp32->modem, esp32->response_buffer, sizeof(esp32->response_buffer), &esp32->response_length, &response_status)) {
                break;
            }

            if(response_status == SERIAL_MODEM_RESPONSE_OK) {
                uint8_t *payload;
                uint16_t payload_length;

                parse_ipd_message(esp32->response_buffer, esp32->response_length, &payload, &payload_length, NULL, NULL);
                memmove(esp32->response_buffer, payload, payload_length);
                esp32->response_length = payload_length;
            }
            esp32->response_status = serial_response_to_esp32_status(response_status);
            esp32->at_state = ESP32_AT_IDLE;

            break;
        }
    }
}

Esp32TaskStatus esp32_send_at_command(Esp32 *esp32, uint8_t *command, uint16_t length, uint32_t timeout_ms) 
{
    if(!esp32 || !command || length == 0 || length > ESP32_MAX_BUFFER_SIZE || timeout_ms == 0) return ESP32_TASK_REJECTED;

    if(esp32->at_state != ESP32_AT_IDLE) return ESP32_TASK_BUSY;

    memcpy(esp32->send_buffer, command, length);
    esp32->send_length = length;
    esp32->send_timeout_ms = timeout_ms;
    esp32->last_actitivity_ms = HAL_GetTick();
    esp32->total_send = 0;
    esp32->send_status = ESP32_SEND_PENDING;
    esp32->at_state = ESP32_AT_SENDING;
    return ESP32_TASK_STARTED;
}

Esp32TaskStatus esp32_send_binary(Esp32 *esp32, uint8_t *payload, uint16_t length)
{
    if(esp32 == NULL || esp32->modem == NULL || payload == NULL || length == 0) {
        return ESP32_TASK_REJECTED;
    }

    esp32->bin_payload = payload;
    esp32->bin_payload_length = length;

    int16_t cmd_length = snprintf((char *)esp32->cip_send_buffer, sizeof(esp32->cip_send_buffer), "AT+CIPSEND=%d\r\n", length);

    if(cmd_length < 0) {
        return ESP32_TASK_REJECTED;
    }

    SerialModemTaskStatus send_status = serial_modem_send(esp32->modem, esp32->cip_send_buffer, cmd_length);

    if(send_status == SERIAL_MODEM_TASK_STARTED) {
        esp32->at_state = ESP32_AT_INIT_BIN_SEND;
        esp32->send_status = ESP32_SEND_PENDING;
        esp32->bin_payload = payload;
        esp32->bin_payload_length = length;
        return ESP32_TASK_STARTED;
    } else if(send_status == SERIAL_MODEM_TASK_BUSY) {
        return ESP32_TASK_BUSY;
    } else {
        return ESP32_TASK_REJECTED;
    }
}

bool esp32_is_send_complete(const Esp32 *esp32, Esp32SendStatus *send_status)
{
    if(!esp32 || esp32->at_state != ESP32_AT_IDLE) return false;

    if(send_status) {
        *send_status = esp32->send_status;
    }

    return true;
}

bool esp32_is_response_ready(const Esp32 *esp32, Esp32ResponseStatus *response_status)
{
    if(!esp32 || esp32->at_state != ESP32_AT_IDLE) return false;

    if(response_status) {
        *response_status = esp32->response_status;
    }

    return true;
}

Esp32TaskStatus esp32_receive_at_response(Esp32 *esp32, uint32_t timeout_ms)
{
    if(!esp32 || timeout_ms == 0) return ESP32_TASK_REJECTED;
    if(esp32->at_state != ESP32_AT_IDLE) return ESP32_TASK_BUSY;

    esp32->at_state = ESP32_AT_RECEIVING;
    esp32->response_length = 0;
    esp32->response_status = ESP32_RESPONSE_PENDING;
    esp32->response_timeout_ms = timeout_ms;
    esp32->last_actitivity_ms = HAL_GetTick();

    return ESP32_TASK_STARTED;
}

Esp32TaskStatus esp32_receive_bin_response(Esp32 *esp32)
{
    if(esp32 == NULL || esp32->modem == NULL) {
        return ESP32_TASK_REJECTED;
    }

    if(esp32->at_state != ESP32_AT_IDLE) return ESP32_TASK_BUSY;

    SerialModemTaskStatus status = serial_modem_receive(esp32->modem, parse_bin_response);

    if(status == SERIAL_MODEM_TASK_STARTED) {
        esp32->at_state = ESP32_AT_RECEIVING_BIN;
        esp32->response_status = ESP32_RESPONSE_PENDING;
        esp32->response_length = 0;
        return ESP32_TASK_STARTED; 
    } else if(status == SERIAL_MODEM_TASK_BUSY) {
        return ESP32_TASK_BUSY;
    } else {
        return ESP32_TASK_REJECTED;
    }
}

bool esp32_get_response(Esp32 *esp32, uint8_t *buffer, uint16_t max_length, uint16_t *response_length)
{
    if(!esp32 || esp32->at_state != ESP32_AT_IDLE) return false;

    if(!buffer || !response_length || max_length == 0 || max_length < esp32->response_length) return false;

    memcpy(buffer, esp32->response_buffer, esp32->response_length);
    if(response_length) {
        *response_length = esp32->response_length;
    }

    return true;
}
