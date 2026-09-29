#include "esp32_parsers.h"
#include "serial_modem.h"
#include <stdint.h>
#include <string.h>

#define BUSY_P  "busy p...\r\n"
#define BUSY_S  "busy s...\r\n"
#define OK      "OK\r\n"
#define SEND_OK "SEND OK\r\n"
#define ERROR   "ERROR\r\n"
#define IPD     "+IPD,"
 
#define BUSY_LEN    11U
#define OK_LEN      4U
#define SEND_OK_LEN 9U
#define ERROR_LEN   7U
#define IPD_LEN     5U

static bool idx_of(char *heystack, char *needle, uint16_t *start_idx)
{
    char *str = strstr(heystack, needle);
    if(!str) return false;

    if(start_idx) {
        *start_idx = (uint16_t)(str - heystack);
    }
    return true;
}

bool parse_ipd_message(uint8_t *data, uint16_t length, uint8_t **out_bytes, uint16_t *out_data_length, uint16_t *out_start_idx, uint16_t *out_length) {
    // +IPD,length:data
    // minimal valid message: +IPD,1:x - length>=8
    if(data == NULL || length < 8) return false;

    // +IPD, can be prepended with random bytes
    uint16_t ipd_start_idx = 0;
    bool ipd_found = false;
    for(uint16_t i = 0; i <= length - 5; i++) {
        if(memcmp(&data[i], IPD, IPD_LEN) == 0) {
            ipd_start_idx = i;
            ipd_found = true;
            break;
        }
    }

    if(!ipd_found) {
        return false;
    }


    uint16_t parsed_length = 0;
    uint16_t i = ipd_start_idx + 5;
    while(i < length && data[i] != ':') {
        if(data[i] >= '0' && data[i] <= '9') {
            parsed_length = (parsed_length * 10) + (data[i] - '0');
        } else {
            return false;
        }
        i++;
    }

    if(i == length || data[i] != ':') {
        return false;
    }


    uint16_t pre_data_length = i;
    // there is not enough data

    uint16_t ipd_length = pre_data_length + 1 + parsed_length;
    if(ipd_length > length) {
        return false;
    }
    uint8_t *actual_data = &data[pre_data_length + 1];

    if(out_start_idx) {
        *out_start_idx = ipd_start_idx;
    }
    if(out_length) {
        *out_length = ipd_length - ipd_start_idx;
    }
    if(out_bytes) {
        *out_bytes = actual_data;
    }
    if(out_data_length) {
        *out_data_length = parsed_length;
    }

    return true;
}

bool parse_at_response_status(uint8_t *data, uint16_t length, SerialModemResponseStatus *response_status, uint16_t *msg_start_idx, uint16_t *msg_length) {
    if(data == NULL) return false;
    char *heystack = (char *)data;

    if(idx_of(heystack, OK, msg_start_idx)) {
        *response_status = SERIAL_MODEM_RESPONSE_OK;
        *msg_length = OK_LEN;
    } else if(idx_of(heystack, ERROR, msg_start_idx)) {
        *response_status = SERIAL_MODEM_RESPONSE_ERROR;
        *msg_length = ERROR_LEN;
    } else {
        return false;
    }

    return true;
}

bool parse_prompt_status(uint8_t *data, uint16_t length, SerialModemResponseStatus *response_status, uint16_t *msg_start_idx, uint16_t *msg_length) {
    if(data == NULL) return false;
    char *heystack = (char *)data;

    if(idx_of(heystack, ERROR, msg_start_idx)) {
        *response_status= SERIAL_MODEM_RESPONSE_ERROR;
        *msg_length = ERROR_LEN;
    } else if(idx_of(heystack,  ">", msg_start_idx)) {
        *response_status = SERIAL_MODEM_RESPONSE_OK;
        *msg_length = 1;
    } else {
        return false;
    }

    return true;
}

bool parse_bin_send_status(uint8_t *data, uint16_t length, SerialModemResponseStatus *response_status, uint16_t *msg_start_idx, uint16_t *msg_length) {
    if(data == NULL) return false;
    char *heystack = (char *)data;

    if(idx_of(heystack, ERROR, msg_start_idx)) {
        *response_status = SERIAL_MODEM_RESPONSE_ERROR;
        *msg_length = ERROR_LEN;
    } else if(idx_of(heystack, SEND_OK, msg_start_idx)) {
        *response_status = SERIAL_MODEM_RESPONSE_OK;
        *msg_length = SEND_OK_LEN;
    } else {
        return false;
    }

    return true;
}

bool parse_bin_response(uint8_t *data, uint16_t length, SerialModemResponseStatus *response_status, uint16_t *msg_start_idx, uint16_t *msg_length) {
    if(data == NULL) return false;
    char *heystack = (char *)data;

    if(length < 7) {
        return false;
    } else if(parse_ipd_message((uint8_t *)data, length, NULL, NULL, msg_start_idx, msg_length)) {
        *response_status = SERIAL_MODEM_RESPONSE_OK;
    } else if(idx_of(heystack, ERROR, msg_start_idx)) {
        *response_status = SERIAL_MODEM_RESPONSE_ERROR;
        *msg_length = ERROR_LEN;
    } else {
        return false;
    }

    return true;
}
