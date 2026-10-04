#include "esp32_parsers.h"
#include <stdint.h>
#include <string.h>

static const uint8_t BUSY_P[]   = "busy p...\r\n";
static const uint8_t BUSY_S[]   = "busy s...\r\n";
static const uint8_t OK[]       = "OK\r\n";
static const uint8_t SEND_OK[]  = "SEND OK\r\n";
static const uint8_t ERROR[]    = "ERROR\r\n";
static const uint8_t IPD[]      = "+IPD,";
static const uint8_t PROMPT[]   = "OK\r\n\r\n>";

static const uint8_t WIFI_CONNECTED[]   = "WIFI CONNECTED\r\n";
static const uint8_t WIFI_GOT_IP[]      = "WIFI GOT IP\r\n";
static const uint8_t WIFI_DISCONNECT[]  = "WIFI DISCONNECT\r\n";
static const uint8_t TCP_CONNECTED[]    = "0,CONNECT\r\n";
static const uint8_t TCP_CLOSED[]       = "0,CLOSED\r\n";

#define BUSY_LEN    sizeof(BUSY_P) - 1 
#define OK_LEN      sizeof(OK) - 1
#define SEND_OK_LEN sizeof(SEND_OK) - 1
#define ERROR_LEN   sizeof(ERROR) - 1
#define IPD_LEN     sizeof(IPD) - 1
#define PROMPT_LEN  sizeof(PROMPT) - 1

#define WIFI_CONNECTED_LEN  sizeof(WIFI_CONNECTED) - 1
#define WIFI_GOT_IP_LEN     sizeof(WIFI_GOT_IP) - 1
#define WIFI_DISCONNECT_LEN sizeof(WIFI_DISCONNECT) - 1 
#define TCP_CONNECTED_LEN   sizeof(TCP_CONNECTED) - 1
#define TCP_CLOSED_LEN      sizeof(TCP_CLOSED) - 1
 

static bool find(uint8_t *heystack, uint16_t heystack_length, const uint8_t *needle, uint16_t needle_len, uint16_t *response_start_idx)
{
    if(!heystack || !needle) return false;
    if (needle_len == 0 || heystack_length < needle_len) return false;

    for (uint16_t i = 0; i <= heystack_length - needle_len; i++) {
        if (memcmp(heystack + i, needle, needle_len) == 0) {
            if(response_start_idx)  *response_start_idx = i;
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

    uint16_t idx;
    AtStatus s;
    uint16_t len;
    if(find(data, length, OK, OK_LEN, &idx)) {
        s = AT_OK;
        len = idx + OK_LEN;
    } else if(find(data, length, ERROR, ERROR_LEN, &idx)) {
        s = AT_ERROR;
        len = idx + ERROR_LEN;
    } else if(find(data, length, BUSY_P, BUSY_LEN, &idx) || find(data, length, BUSY_S, BUSY_LEN, &idx)) {
        s = AT_BUSY;
        len = idx + BUSY_LEN;
    } else {
        return false;
    }

    if(status) *status = s;
    if(consumed_length) *consumed_length = len;

    return true;
}

bool parse_prompt_status(uint8_t *data, uint16_t length, AtStatus *status, uint16_t *consumed_length) {
    if(!data || length == 0) return false;

    uint16_t start_idx;
    if(find(data, length, PROMPT, PROMPT_LEN, &start_idx)) {
        if(status) *status = AT_OK;
        if(consumed_length) *consumed_length = start_idx + PROMPT_LEN;
        return true;
    } else if(find(data, length, ERROR, ERROR_LEN, &start_idx)) {
        if(status) *status = AT_ERROR;
        if(consumed_length) *consumed_length = start_idx + ERROR_LEN;
        return true;
    }
    return false;
}

bool parse_bin_send_status(uint8_t *data, uint16_t length, AtStatus *status, uint16_t *consumed_length) {
    if(!data || length == 0) return false;

    uint16_t start_idx;
    if(find(data, length, SEND_OK, SEND_OK_LEN, &start_idx)) {
        if(status) *status = AT_OK;
        if(consumed_length) *consumed_length = start_idx + SEND_OK_LEN;
        return true;
    } else if(find(data, length, ERROR, ERROR_LEN, &start_idx)) {
        if(status) *status = AT_ERROR;
        if(consumed_length) *consumed_length = start_idx + ERROR_LEN;
        return true;
    }
    return false;
}

bool parse_network_event(uint8_t *data, uint16_t length, AtNetworkEvent *event, uint8_t **event_start, uint16_t *event_length)
{
    if(!data || length == 0) return false;

    AtNetworkEvent ev;
    uint16_t start_idx;
    uint16_t ev_length;
    if(find(data, length, WIFI_GOT_IP, WIFI_GOT_IP_LEN, &start_idx)) {
        ev = AT_WIFI_GOT_IP;
        ev_length = WIFI_GOT_IP_LEN;
    } else if(find(data, length, WIFI_DISCONNECT, WIFI_DISCONNECT_LEN, &start_idx)) {
        ev = AT_WIFI_DISCONNECT;
        ev_length = WIFI_DISCONNECT_LEN;
    } else if(find(data, length, WIFI_CONNECTED, WIFI_CONNECTED_LEN, &start_idx)) {
        ev = AT_WIFI_CONNECTED;
        ev_length = WIFI_CONNECTED_LEN;
    } else if(find(data, length, TCP_CONNECTED, TCP_CONNECTED_LEN, &start_idx)) {
        ev = AT_TCP_CONNECTED;
        ev_length = TCP_CONNECTED_LEN;
    } else if(find(data, length, TCP_CLOSED, TCP_CLOSED_LEN, &start_idx)) {
        ev = AT_TCP_CLOSED;
        ev_length = TCP_CLOSED_LEN;
    } else {
        return false;
    }

    if(event) *event = ev;
    if(event_start) *event_start = data + start_idx;
    if(event_length) *event_length = ev_length; 

    return true;
}
