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

static Esp32Status serial_response_to_esp32_status(SerialModemResponseStatus status) {
    switch (status) {
        case SERIAL_MODEM_RESPONSE_TIMEOUT:
            return ESP32_STATUS_TIMEOUT;
        case SERIAL_MODEM_RESPONSE_OVERFLOW:
            return ESP32_STATUS_OVERFLOW;
        case SERIAL_MODEM_RESPONSE_ERROR:
            return ESP32_STATUS_ERROR;
        case SERIAL_MODEM_RESPONSE_OK:
            return ESP32_STATUS_OK;
        default:
            return ESP32_STATUS_UNAVAILABLE;
    }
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
            } else if(send_status != SERIAL_MODEM_SEND_OK) {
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
        {
            uint16_t response_length;
            SerialModemResponseStatus status;
            if(!serial_modem_is_response_available(esp32->modem, &response_length, &status)) {
                break;
            }

            esp32->response_length = response_length;
            esp32->response_status = serial_response_to_esp32_status(status);
            esp32->state = ESP32_AT_RESPONSE_READY;

            break;
        }

        case ESP32_AT_RESPONSE_READY:
            // wait for clear response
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

Esp32Status esp32_send_at_command(Esp32 *esp32, uint8_t *command, uint16_t length) {
    if(esp32 == NULL || esp32->modem == NULL || command == NULL || length == 0) {
        return ESP32_STATUS_INVALID_ARG;
    }

    if(esp32->state != ESP32_STATE_AT) return ESP32_STATUS_INVALID_STATE;

    esp32->response_length = 0;
    esp32->response_status = ESP32_STATUS_PENDING;

    SerialModemTaskStatus send_status = serial_modem_send(esp32->modem, command, length);

    if(send_status == SERIAL_MODEM_TASK_STARTED) {
        esp32->state = ESP32_SENDING_AT_COMMAND;
        return ESP32_STATUS_OK;
    } else if(send_status == SERIAL_MODEM_TASK_BUSY) {
        return ESP32_STATUS_PENDING;
    } else {
        return ESP32_STATUS_INVALID_ARG;
    }
}

Esp32Status esp32_receive_at_response(
    Esp32 *esp32,
    uint8_t **response,
    uint16_t *length
) {
    if(esp32 == NULL || esp32->modem == NULL || response == NULL || length == NULL) {
        return ESP32_STATUS_INVALID_ARG;
    }

    *length = 0;

    if(esp32->state == ESP32_SENDING_AT_COMMAND || esp32->state == ESP32_RECEIVING_AT_RESPONSE) {
        return ESP32_STATUS_PENDING;
    }

    if(esp32->state != ESP32_AT_RESPONSE_READY) {
        return ESP32_STATUS_UNAVAILABLE;
    }

    *response = esp32->response_buffer;
    *length = esp32->response_length;
    return esp32->response_status;
}

void esp32_clear_at_response(Esp32 *esp32) {
    if(esp32 == NULL || esp32->state != ESP32_AT_RESPONSE_READY) return;
    esp32->state = ESP32_STATE_AT;
}

const char *esp32_status_str(Esp32Status status) {
    switch (status) {
        case ESP32_STATUS_OK:
            return "ESP32_STATUS_OK";
        case ESP32_STATUS_ERROR:
            return "ESP32_STATUS_ERROR";
        case ESP32_STATUS_TIMEOUT:
            return "ESP32_STATUS_TIMEOUT";
        case ESP32_STATUS_OVERFLOW:
            return "ESP32_STATUS_OVERFLOW";
        case ESP32_STATUS_PENDING:
            return "ESP32_STATUS_PENDING";
        case ESP32_STATUS_UNAVAILABLE:
            return "ESP32_STATUS_UNAVAILABLE";
        case ESP32_STATUS_INVALID_ARG:
            return "ESP32_STATUS_INVALID_ARG";
        case ESP32_STATUS_INVALID_STATE:
            return "ESP32_STATUS_INVALID_STATE";
        default:
            return "undefined esp32 status";
    };
}
