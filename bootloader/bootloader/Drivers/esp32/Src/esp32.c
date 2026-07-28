#include "esp32.h"

static bool parse_at_response_status(const uint8_t *data, const uint16_t length, SerialModemResponseStatus *response_status) {
    if(data == NULL) return false;
    const char *heystack = (char *)data;

    SerialModemResponseStatus tmp_status;

    if(strstr(heystack, "OK\r\n") != NULL) {
        tmp_status = SERIAL_MODEM_RESPONSE_OK;
    } else if(strstr(heystack, "ERROR\r\n") != NULL) {
        tmp_status = SERIAL_MODEM_RESPONSE_ERROR;
    } else {
        tmp_status = SERIAL_MODEM_RESPONSE_PENDING;
    }

    if(response_status != NULL) {
      *response_status = tmp_status;
    }

    return tmp_status == SERIAL_MODEM_RESPONSE_OK || tmp_status == SERIAL_MODEM_RESPONSE_ERROR;
}

bool esp32_init(Esp32 *esp32, SerialModem *modem) {
    if(esp32 == NULL || modem == NULL) return false;

    esp32->modem = modem;
    esp32->state = ESP32_EXITTING_PASSTHROUGH_MODE;

    return true;
}

void esp32_tick(Esp32 *esp32) {
    if(esp32 == NULL || esp32->modem == NULL) return;
    serial_modem_tick(esp32->modem);

    switch(esp32->state) {
        case ESP32_EXITTING_PASSTHROUGH_MODE:
            // TODO: actually exit passthrough mode
            esp32->state = ESP32_STATE_AT;
            break;

        case ESP32_SENDING_AT_COMMAND:
            SerialModemSendStatus send_status;

            if(!serial_modem_is_send_complete(esp32->modem, &send_status)) {
                break;
            }

            if(send_status == SERIAL_MODEM_SEND_TIMEOUT) {
                esp32->state = ESP32_STATE_AT;
                break;
            } else if(send_status == SERIAL_MODEM_SEND_PENDING) {
                break;
            }

            SerialModemTaskStatus receive_status = serial_modem_receive(
                esp32->modem,
                esp32->response_buffer,
                ESP32_AT_BUFFER_SIZE, 
                parse_at_response_status
            );

            if(receive_status == SERIAL_MODEM_TASK_STARTED) {
                esp32->state = ESP32_RECEIVING_AT_RESPONSE;
            } else if(receive_status == SERIAL_MODEM_TASK_REJECTED) {
                esp32->state = ESP32_STATE_AT;
            }
            // retry on SERIAL_MODEM_TASK_BUSY
            break;

        case ESP32_RECEIVING_AT_RESPONSE:
            // wait for esp32_receive_at_response() call to set the state
            break;

        default: 
            // TODO: Handle unknown states
            esp32->state = ESP32_STATE_AT;
            break;
    }
}

bool esp32_enable_passthrough(Esp32 *esp32) {
    if(esp32 == NULL || esp32->state != ESP32_STATE_AT) return false;

    esp32->state = ESP32_ENABLING_WIFI_MODE;

    return true;
}

bool esp32_exit_passthrough(Esp32 *esp32) {
    if(esp32 == NULL || esp32->state != ESP32_STATE_PASSTHROUGH) return false;

    esp32->state = ESP32_EXITTING_PASSTHROUGH_MODE;
    return true;
}

Esp32AtSendStatus esp32_send_at_command(Esp32 *esp32, uint8_t *command, uint16_t length) {
    if(esp32 == NULL || esp32->modem == NULL || command == NULL || length == 0) {
        return ESP32_AT_SEND_INVALID_ARG;
    }

    if(esp32->state != ESP32_STATE_AT) return ESP32_AT_SEND_INVALID_STATE;

    SerialModemTaskStatus send_status = serial_modem_send(esp32->modem, command, length);

    if(send_status == SERIAL_MODEM_TASK_STARTED) {
        esp32->state = ESP32_SENDING_AT_COMMAND;
        return ESP32_AT_SEND_OK;
    } else if(send_status == SERIAL_MODEM_TASK_BUSY) {
        return ESP32_AT_SEND_BUSY;
    } else {
        return ESP32_AT_SEND_INVALID_ARG;
    }
}

Esp32AtResponseStatus esp32_receive_at_response(
    Esp32 *esp32,
    uint8_t *response,
    uint16_t *response_length,
    uint16_t max_response_length
) {
    if(esp32 == NULL || esp32->modem == NULL || response == NULL || response_length == NULL || max_response_length == 0) {
        return ESP32_AT_RESPONSE_INVALID_ARG;
    }

    if(esp32->state == ESP32_SENDING_AT_COMMAND) {
        return ESP32_AT_RESPONSE_PENDING;
    }

    if(esp32->state != ESP32_RECEIVING_AT_RESPONSE) {
        return ESP32_AT_RESPONSE_UNAVAILABLE;
    }

    *response_length = 0;
    SerialModemResponseStatus response_status;
    uint16_t actual_length;

    if(!serial_modem_is_response_available(esp32->modem, &actual_length, &response_status)) {
        return ESP32_AT_RESPONSE_PENDING;
    }

    if(response_status == SERIAL_MODEM_RESPONSE_TIMEOUT) {
        esp32->state = ESP32_STATE_AT;
        return ESP32_AT_RESPONSE_TIMEOUT;
    }  

    *response_length = actual_length > max_response_length ? max_response_length : actual_length;
    esp32->state = ESP32_STATE_AT;
    memcpy(response, esp32->response_buffer, *response_length);

    if(actual_length > max_response_length || response_status == SERIAL_MODEM_RESPONSE_OVERFLOW) {
        return ESP32_AT_RESPONSE_OVERFLOW;
    } 

    if(response_status == SERIAL_MODEM_RESPONSE_OK) {
        return ESP32_AT_RESPONSE_OK;
    } else if(response_status == SERIAL_MODEM_RESPONSE_ERROR) {
        return ESP32_AT_RESPONSE_ERROR;
    }

    // all the states are handled above
    return ESP32_AT_RESPONSE_UNAVAILABLE;
}
