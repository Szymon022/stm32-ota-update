#include "esp32_parsers.h"

bool parse_ipd_message(const uint8_t *data, const uint16_t length, uint8_t **out_bytes, uint16_t *out_bytes_length) {
    // +IPD,length:data
    // minimal valid message: +IPD,1:x - length>=8
    if(data == NULL || length < 8) return false;

    // +IPD, can be prepended with random bytes
    uint16_t ipd_start_idx = 0;
    bool ipd_found = false;
    for(uint16_t i = 0; i <= length - 5; i++) {
        if(memcmp(&data[i], "+IPD,", 5) == 0) {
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

    if(pre_data_length + 1 + parsed_length != length) {
        return false;
    }
    uint8_t *actual_data = &data[pre_data_length + 1];


    if(out_bytes_length != NULL) {
        *out_bytes_length = parsed_length;
    }
    if(out_bytes != NULL) {
        *out_bytes = actual_data;
    }

    return true;
}
