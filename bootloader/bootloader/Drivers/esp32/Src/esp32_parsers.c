#include "esp32_parsers.h"
#include <stdint.h>
#include <string.h>

#define BUSY_P  (uint8_t *)"busy p...\r\n"
#define BUSY_S  (uint8_t *)"busy s...\r\n"
#define OK      (uint8_t *)"OK\r\n"
#define SEND_OK (uint8_t *)"SEND OK\r\n"
#define ERROR   (uint8_t *)"ERROR\r\n"
#define IPD     (uint8_t *)"+IPD,"
#define PROMPT  (uint8_t *)"OK\r\n\r\n>"
 
#define BUSY_LEN    11U
#define OK_LEN      4U
#define SEND_OK_LEN 9U
#define ERROR_LEN   7U
#define IPD_LEN     5U
#define PROMPT_LEN  7U

static bool find(uint8_t *heystack, uint16_t heystack_length, uint8_t *needle, uint16_t needle_len, uint16_t *response_length)
{
    if(!heystack || !needle) return false;
    if (needle_len == 0 || heystack_length < needle_len) return false;

    for (uint16_t i = 0; i <= heystack_length - needle_len; i++) {
        if (memcmp(heystack + i, needle, needle_len) == 0) {
            if(response_length) *response_length = i + needle_len;
            return true;
        }
    }

    return false;
}

bool parse_ipd_message_with_length(uint8_t *data, uint16_t length, uint8_t **out_bytes, uint16_t *out_data_length, uint8_t **ipd_start, uint16_t *out_msg_length)
{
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
            if(ipd_start) *ipd_start = data + i;
            break;
        }
    }

    if(!ipd_found) {
        return false;
    }

    uint16_t parsed_length = 0;
    uint16_t i = ipd_start_idx + IPD_LEN;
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

    // we are at the first byte of data
    i += 1;

    // not enough data
    if(i + parsed_length > length) {
        return false;
    }

    if(out_bytes) {
        *out_bytes = data + i;
    }


    if(out_data_length) {
        *out_data_length = parsed_length;
    }

    if(out_msg_length) {
        *out_msg_length = i + parsed_length - ipd_start_idx;
    }

    return true;
}

bool parse_at_status(uint8_t *data, uint16_t length, AtStatus *status, uint16_t *consumed_length)
{
    if(!data || length == 0) return false;

    if(find(data, length, OK, OK_LEN, consumed_length)) {
        if(status) *status = AT_OK;
        return true;
    } else if(find(data, length, ERROR, ERROR_LEN, consumed_length)) {
        if(status) *status = AT_ERROR;
        return true;
    } else if(find(data, length, BUSY_P, BUSY_LEN, consumed_length) || find(data, length, BUSY_S, BUSY_LEN, consumed_length)) {
        if(status) *status = AT_BUSY;
        return true;
    }

    return false;
}

bool parse_prompt_status(uint8_t *data, uint16_t length, AtStatus *status, uint16_t *consumed_length) {
    if(!data || length == 0) return false;

    if(find(data, length, PROMPT, PROMPT_LEN, consumed_length)) {
        if(status) *status = AT_OK;
        return true;
    } else if(find(data, length, ERROR, ERROR_LEN, consumed_length)) {
        if(status) *status = AT_ERROR;
        return true;
    }
    return false;
}

bool parse_bin_send_status(uint8_t *data, uint16_t length, AtStatus *status, uint16_t *consumed_length) {
    if(!data || length == 0) return false;

    if(find(data, length, SEND_OK, SEND_OK_LEN, consumed_length)) {
        if(status) *status = AT_OK;
        return true;
    } else if(find(data, length, ERROR, ERROR_LEN, consumed_length)) {
        if(status) *status = AT_ERROR;
        return true;
    }
    return false;
}
