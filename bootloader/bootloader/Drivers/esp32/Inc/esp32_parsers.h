#ifndef ESP32_PARSERS_H
#define ESP32_PARSERS_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

typedef enum {
    AT_OK,
    AT_ERROR,
    AT_BUSY,
} AtStatus;

typedef enum {
    AT_WIFI_CONNECTED,
    AT_WIFI_GOT_IP,
    AT_WIFI_DISCONNECT,
    AT_TCP_CONNECTED,
    AT_TCP_CLOSED
} AtNetworkEvent;

bool parse_ipd_message_with_length(uint8_t *data, uint16_t length, uint8_t **out_bytes, uint16_t *out_data_length, uint8_t **ipd_start, uint16_t *out_msg_length);
bool parse_at_status(uint8_t *data, uint16_t length, AtStatus *status, uint16_t *response_length);
bool parse_prompt_status(uint8_t *data, uint16_t length, AtStatus *status, uint16_t *response_length);
bool parse_bin_send_status(uint8_t *data, uint16_t length, AtStatus *status, uint16_t *response_length); 

bool parse_network_event(uint8_t *data, uint16_t length, AtNetworkEvent *event, uint8_t **event_start, uint16_t *event_length);

#endif // ESP32_PARSERS_H
