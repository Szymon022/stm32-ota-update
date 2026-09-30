#ifndef ESP32_PARSERS_H
#define ESP32_PARSERS_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "serial_modem.h"

typedef enum {
    AT_OK,
    AT_ERROR,
    AT_BUSY,
} AtStatus;

bool parse_ipd_message(uint8_t *data, uint16_t length, uint8_t **out_bytes, uint16_t *out_data_length, uint16_t *out_start_idx, uint16_t *out_length);
bool parse_at_response_status(uint8_t *data, uint16_t length, SerialModemResponseStatus *response_status, uint16_t *msg_start_idx, uint16_t *msg_length); 
bool parse_at_status(uint8_t *data, uint16_t length, AtStatus *status);
bool parse_prompt_status(uint8_t *data, uint16_t length, SerialModemResponseStatus *response_status, uint16_t *msg_start_idx, uint16_t *msg_length); 
bool parse_bin_send_status(uint8_t *data, uint16_t length, SerialModemResponseStatus *response_status, uint16_t *msg_start_idx, uint16_t *msg_length); 
bool parse_bin_response(uint8_t *data, uint16_t length, SerialModemResponseStatus *response_status, uint16_t *msg_start_idx, uint16_t *msg_length); 

#endif // ESP32_PARSERS_H
