#include "esp32.h"
#include "stdio.h"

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

static bool parse_prompt_status(const uint8_t *data, const uint16_t length, SerialModemResponseStatus *response_status) {
    if(data == NULL) return false;

    const char *heystack = (char *)data;

    SerialModemResponseStatus status;

    if(strstr(heystack,  "ERROR\r\n") != NULL) {
        status = SERIAL_MODEM_RESPONSE_ERROR;
    } else if(strstr(heystack,  ">\r\n") != NULL) {
        status = SERIAL_MODEM_RESPONSE_OK;
    } else {
        status = SERIAL_MODEM_RESPONSE_PENDING;
    }

    if(response_status != NULL) {
        *response_status = status;
    }

    return status == SERIAL_MODEM_RESPONSE_OK || status == SERIAL_MODEM_RESPONSE_ERROR;
}

static bool parse_bin_send_status(const uint8_t *data, const uint16_t length, SerialModemResponseStatus *response_status) {
    if(data == NULL) return false;

    const char *heystack = (char *)data;

    SerialModemResponseStatus status;

    if(strstr(heystack,  "ERROR\r\n") != NULL) {
        status = SERIAL_MODEM_RESPONSE_ERROR;
    } else if(strstr(heystack, "SEND OK\r\n") != NULL) {
        status = SERIAL_MODEM_RESPONSE_OK;
    } else {
        status = SERIAL_MODEM_RESPONSE_PENDING;
    }

    if(response_status != NULL) {
        *response_status = status;
    }

    return status == SERIAL_MODEM_RESPONSE_OK || status == SERIAL_MODEM_RESPONSE_ERROR;
}

static bool parse_bin_response(const uint8_t *data, const uint16_t length, SerialModemResponseStatus *response_status) {
    if(data == NULL) return false;

    uint8_t *payload;
    uint16_t payload_length;

    SerialModemResponseStatus status;

    if(!parse_ipd_message(data, length, &payload, &payload_length)) {
        if(length >= 7 && memcmp((char *)data, "ERROR\r\n", 7) == 0) {
            status = SERIAL_MODEM_RESPONSE_ERROR;
        } else {
            status = SERIAL_MODEM_RESPONSE_PENDING;
        }
    } else {
       status = SERIAL_MODEM_RESPONSE_OK; 
    }

    if(response_status != NULL) {
        *response_status = status;
    }

    return status == SERIAL_MODEM_RESPONSE_OK || status == SERIAL_MODEM_RESPONSE_ERROR;
}

bool esp32_init(Esp32 *esp32, SerialModem *modem) {
    if(esp32 == NULL || modem == NULL) return false;

    esp32->modem = modem;
    esp32->state = ESP32_STATE_AT;
    esp32->at_state = ESP32_AT_IDLE;

    esp32->response_length = 0;
    esp32->response_status = ESP32_STATUS_UNAVAILABLE;

    esp32->bin_payload = NULL;
    esp32->bin_payload_length = 0;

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

static void handle_at_state(Esp32 *esp32) {
    if(esp32 == NULL || esp32->state != ESP32_STATE_AT) return;

    switch(esp32->at_state) {
        case ESP32_AT_IDLE:
            // wait
            break;

        case ESP32_AT_SENDING:
        {
            SerialModemSendStatus send_status;

            if(!serial_modem_is_send_complete(esp32->modem, &send_status)) {
                break;
            }

            if(send_status == SERIAL_MODEM_SEND_TIMEOUT) {
                esp32->at_state = ESP32_AT_IDLE;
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
                esp32->at_state = ESP32_AT_RECEIVING;
            } else if(receive_status == SERIAL_MODEM_TASK_REJECTED) {
                esp32->at_state = ESP32_AT_IDLE;
            }
            // retry on SERIAL_MODEM_TASK_BUSY
            break;
        }
        
        case ESP32_AT_RECEIVING:
        {
            uint16_t response_length;
            SerialModemResponseStatus status;
            if(!serial_modem_is_response_available(esp32->modem, &response_length, &status)) {
                break;
            }

            esp32->response_length = response_length;
            esp32->response_status = serial_response_to_esp32_status(status);
            esp32->at_state = ESP32_AT_RESPONSE_READY;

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
                break;
            } else if(status == SERIAL_MODEM_SEND_PENDING) {
                break;
            }

            SerialModemTaskStatus receive_status = serial_modem_receive(
                esp32->modem,
                esp32->response_buffer,
                ESP32_AT_BUFFER_SIZE,
                parse_prompt_status
            );

            if(receive_status == SERIAL_MODEM_TASK_STARTED) {
                esp32->at_state = ESP32_AT_WAITING_FOR_PROMPT;
            } else if(receive_status == SERIAL_MODEM_TASK_REJECTED) {
                esp32->state = ESP32_STATE_ERROR;
                esp32->at_state = ESP32_AT_IDLE;
            }

            break;
        }

        case ESP32_AT_WAITING_FOR_PROMPT:
        {
            SerialModemResponseStatus status;
            if(!serial_modem_is_response_available(esp32->modem, NULL, &status)) {
                break;
            }

            esp32->response_length = 0;

            if(status != SERIAL_MODEM_RESPONSE_OK) {
                esp32->state = ESP32_STATE_ERROR;
                esp32->at_state = ESP32_AT_IDLE;
                break;
            }

            SerialModemTaskStatus send_status = serial_modem_send(esp32->modem, esp32->bin_payload, esp32->bin_payload_length);
            if(send_status == SERIAL_MODEM_TASK_STARTED) {
                esp32->at_state = ESP32_AT_SENDING_BIN;
                break;
            } else if (send_status == SERIAL_MODEM_TASK_REJECTED) {
                esp32->state = ESP32_STATE_ERROR;
                esp32->at_state = ESP32_AT_IDLE;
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
                break;
            } else if(send_status == SERIAL_MODEM_SEND_PENDING) {
                break;
            }

            SerialModemTaskStatus receive_status = serial_modem_receive(
                esp32->modem,
                esp32->response_buffer,
                ESP32_AT_BUFFER_SIZE,
                parse_bin_send_status
            );

            if(receive_status == SERIAL_MODEM_TASK_STARTED) {
                esp32->at_state = ESP32_AT_RECEIVING_BIN_SEND_STATUS;
            } else if(receive_status == SERIAL_MODEM_TASK_REJECTED) {
                esp32->state = ESP32_STATE_ERROR;
                esp32->at_state = ESP32_AT_IDLE;
            }
            break;
        }

        case ESP32_AT_RECEIVING_BIN_SEND_STATUS:
        {
            SerialModemResponseStatus status;
            if(!serial_modem_is_response_available(esp32->modem, NULL, &status)) {
                break;
            }

            esp32->response_length = 0;

            if(status != SERIAL_MODEM_RESPONSE_OK) {
                esp32->state = ESP32_STATE_ERROR;
                esp32->at_state = ESP32_AT_IDLE;
                break;
            }

            SerialModemTaskStatus send_status = serial_modem_receive(
                esp32->modem,
                esp32->response_buffer,
                ESP32_AT_BUFFER_SIZE,
                parse_bin_response
            );

            if(send_status == SERIAL_MODEM_TASK_STARTED) {
                esp32->at_state = ESP32_AT_RECEIVING_BIN;
                break;
            } else if (send_status == SERIAL_MODEM_TASK_REJECTED) {
                esp32->state = ESP32_STATE_ERROR;
                esp32->at_state = ESP32_AT_IDLE;
                break;
            }
            
            break;
            break;
        }

        case ESP32_AT_RECEIVING_BIN:
        {
            uint16_t response_length;
            SerialModemResponseStatus response_status;
            if(!serial_modem_is_response_available(esp32->modem, &response_length, &response_status)) {
                break;
            }

            if(response_status == SERIAL_MODEM_RESPONSE_OK) {
                uint16_t payload_length;
                uint8_t *payload;

                parse_ipd_message(esp32->response_buffer, response_length, &payload, &payload_length);
                memmove(esp32->response_buffer, payload, payload_length);
                esp32->response_length = payload_length;
            } else {
                esp32->response_length = response_length,
                esp32->at_state = ESP32_AT_RESPONSE_READY;
            }
            esp32->response_status = serial_response_to_esp32_status(response_status);
            esp32->at_state = ESP32_AT_RESPONSE_READY;

            break;
        }

        case ESP32_AT_RESPONSE_READY:
            // wait for clear response
            break;
    }
}

void esp32_tick(Esp32 *esp32) {
    if(esp32 == NULL || esp32->modem == NULL) return;
    serial_modem_tick(esp32->modem);

    switch(esp32->state) {
        case ESP32_STATE_ERROR:
            break;

        case ESP32_STATE_AT:
            handle_at_state(esp32);
            break;
    }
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
        esp32->at_state = ESP32_AT_SENDING;
        return ESP32_STATUS_OK;
    } else if(send_status == SERIAL_MODEM_TASK_BUSY) {
        return ESP32_STATUS_PENDING;
    } else {
        return ESP32_STATUS_INVALID_ARG;
    }
}

Esp32Status esp32_send_binary(Esp32 *esp32, uint8_t *payload, uint16_t length) {
    if(esp32 == NULL || esp32->modem == NULL || payload == NULL || length == 0) {
        return ESP32_STATUS_INVALID_ARG;
    }

    if(esp32->state != ESP32_STATE_AT) return ESP32_STATUS_INVALID_STATE;

    esp32->response_length = 0;
    esp32->response_status = ESP32_STATUS_PENDING;
    esp32->bin_payload = NULL;
    esp32->bin_payload_length = 0;

    uint8_t cmd_length = snprintf((char *)esp32->cip_send_buffer, sizeof(esp32->cip_send_buffer), "AT+CIPSEND=%d\r\n", length);

    if(cmd_length < 0) {
        return ESP32_STATUS_INVALID_ARG;
    }

    SerialModemTaskStatus send_status = serial_modem_send(esp32->modem, esp32->cip_send_buffer, cmd_length);

    if(send_status == SERIAL_MODEM_TASK_STARTED) {
        esp32->at_state = ESP32_AT_INIT_BIN_SEND;
        esp32->bin_payload = payload;
        esp32->bin_payload_length = length;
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

    if(esp32->state != ESP32_STATE_AT) {
        return ESP32_STATUS_INVALID_STATE;
    }

    *length = 0;

    if(esp32->at_state == ESP32_AT_RESPONSE_READY) {
        *response = esp32->response_buffer;
        *length = esp32->response_length;
        return esp32->response_status;
    } else if(esp32->at_state == ESP32_AT_SENDING || esp32->at_state == ESP32_AT_RECEIVING) {
        return ESP32_STATUS_PENDING;
    } else {
        return ESP32_STATUS_UNAVAILABLE;
    }
}

void esp32_clear_at_response(Esp32 *esp32) {
    if(esp32 == NULL || esp32->state != ESP32_STATE_AT) return;
    if(esp32->at_state != ESP32_AT_RESPONSE_READY) return;

    esp32->response_length = 0;
    esp32->response_status = ESP32_STATUS_UNAVAILABLE;
    esp32->at_state = ESP32_AT_IDLE;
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
