#include "esp32.h"
#include "esp32_parsers.h"
#include "stdio.h"
#include "stm32f4xx_hal.h"
#include "uart.h"
#include <stdint.h>
#include <string.h>

#define IPD_HEADER      "+IPD,"
#define IPD_HEADER_LEN  5

bool esp32_init(Esp32 *esp32, Uart *uart, Esp32IpdCallback ipd_callback, Esp32NetworkEventCallback network_callback, void *context) 
{
    if(!esp32 || !uart) return false;

    esp32->uart = uart;
    esp32->state = ESP32_IDLE;

    esp32->ipd_callback = ipd_callback;
    esp32->context = context;
    esp32->network_callback = network_callback;

    esp32->send_length = 0;
    esp32->total_send = 0;

    esp32->response_length = 0;

    return true;
}

static void consume_response(Esp32 *esp32, uint16_t consumed_length)
{
    uint16_t bytes_remaining = esp32->response_length - consumed_length;
    memmove(esp32->response_buffer, esp32->response_buffer + consumed_length, bytes_remaining);
    esp32->response_length -= consumed_length;
    esp32->response_buffer[esp32->response_length] = '\0';
}

static void consume_ipd_messages(Esp32 *esp32)
{
    uint8_t *payload;
    uint16_t payload_length;
    uint8_t *ipd_start;
    uint16_t ipd_length;
    while(parse_ipd_message(esp32->response_buffer, esp32->response_length, &payload, &payload_length, &ipd_start, &ipd_length)) {
        if(esp32->ipd_callback) {
            esp32->ipd_callback(payload, payload_length, esp32->context);
        }

        uint16_t ipd_start_offset = ipd_start - esp32->response_buffer;
        uint16_t bytes_after_ipd = esp32->response_length - ipd_start_offset - ipd_length;

        memmove(ipd_start, ipd_start + ipd_length, bytes_after_ipd);
        esp32->response_length -= ipd_length;
        esp32->response_buffer[esp32->response_length] = '\0';
    }
}

static void consume_network_events(Esp32 *esp32)
{
    AtNetworkEvent event;
    uint8_t *event_start;
    uint16_t event_length;
    while(parse_network_event(esp32->response_buffer, esp32->response_length, &event, &event_start, &event_length)) {
        if(event != AT_WIFI_CONNECTED && esp32->network_callback) {
            if(event == AT_WIFI_DISCONNECT) {
                esp32->network_callback(ESP32_WIFI_DISCONNECTED, esp32->context);
            } else if(event == AT_WIFI_GOT_IP) {
                esp32->network_callback(ESP32_WIFI_CONNECTED, esp32->context);
            } else if(event == AT_TCP_CONNECTED) {
                esp32->network_callback(ESP32_TCP_CONNECTED, esp32->context);
            } else if(event == AT_TCP_CLOSED) {
                esp32->network_callback(ESP32_TCP_DISCONNECTED, esp32->context);
            }
        }

        uint16_t event_offset = event_start - esp32->response_buffer;
        uint16_t bytes_after_event = esp32->response_length - event_offset - event_length;

        memmove(event_start, event_start + event_length, bytes_after_event);
        esp32->response_length -= event_length;
        esp32->response_buffer[esp32->response_length] = '\0';
    }
}

void esp32_tick(Esp32 *esp32) {
    if(!esp32) return;

    uint16_t space_left = (ESP32_MAX_BUFFER_SIZE - 1) - esp32->response_length;
    uint16_t read_in_tick = 0;
    if(space_left > 0) {
        read_in_tick = uart_read(esp32->uart, esp32->response_buffer + esp32->response_length, space_left);
        esp32->response_length += read_in_tick;
        esp32->response_buffer[esp32->response_length] = '\0';

        if(read_in_tick > 0) {
            esp32->last_uart_activity_ms = HAL_GetTick();
            consume_ipd_messages(esp32);
            consume_network_events(esp32);
        }
    }

    uint32_t current_time = HAL_GetTick();

    switch(esp32->state) {
        case ESP32_IDLE:
            // wait
            break;

        case ESP32_SENDING:
        {
            uint16_t written = uart_write(esp32->uart, esp32->send_buffer + esp32->total_send, esp32->send_length - esp32->total_send);
            esp32->total_send += written;

            if(written == 0) {
                if (current_time - esp32->last_uart_activity_ms > esp32->timeout_ms) {
                    esp32->at_callback(ESP32_TIMEOUT, NULL, 0, esp32->context);
                    esp32->response_length = 0;
                    esp32->state = ESP32_IDLE;
                }
                break;
            } else {
                esp32->last_uart_activity_ms = HAL_GetTick();
            }

            if(esp32->send_length == esp32->total_send) {
                esp32->state = ESP32_RECEIVING;
            }
            break;
        }

        case ESP32_RECEIVING:
        {
            AtStatus status;
            uint16_t consumed_length;
            if(parse_at_status(esp32->response_buffer, esp32->response_length, &status, &consumed_length) && status != AT_BUSY) {
                esp32->at_callback(status == AT_OK ? ESP32_OK : ESP32_ERROR, esp32->response_buffer, consumed_length, esp32->context);
                consume_response(esp32, consumed_length);
                esp32->state = ESP32_IDLE;
                break;
            }

            if(esp32->response_length == ESP32_MAX_BUFFER_SIZE - 1) {
                esp32->at_callback(ESP32_OVERFLOW, NULL, 0, esp32->context);
                esp32->response_length = 0;
                uart_flush(esp32->uart);
                esp32->state = ESP32_IDLE;
                break;
            }

            if(read_in_tick == 0) {
                if(current_time - esp32->last_uart_activity_ms > esp32->timeout_ms) {
                    esp32->at_callback(ESP32_TIMEOUT, NULL, 0, esp32->context);
                    esp32->response_length = 0;
                    esp32->state = ESP32_IDLE;
                }
            }

            break;
        }

        case ESP32_INIT_BIN_SEND:
        {
            uint16_t written = uart_write(esp32->uart, esp32->cip_send_buffer + esp32->cip_total_send, esp32->cip_send_length - esp32->cip_total_send);
            esp32->cip_total_send += written;

            if(written == 0) {
                if(current_time - esp32->last_uart_activity_ms > esp32->timeout_ms) {
                    esp32->at_callback(ESP32_TIMEOUT, NULL, 0, esp32->context);
                    esp32->response_length = 0;
                    esp32->state = ESP32_IDLE;
                }
                break;
            } else {
                esp32->last_uart_activity_ms = HAL_GetTick();
            }

            if(esp32->cip_send_length == esp32->cip_total_send) {
                esp32->state = ESP32_WAITING_FOR_PROMPT;
            }
            break;
        }

        case ESP32_WAITING_FOR_PROMPT:
        {
            AtStatus status;
            uint16_t consumed_length;
            if(parse_prompt_status(esp32->response_buffer, esp32->response_length, &status, &consumed_length)) {
                if(status == AT_OK) {
                    consume_response(esp32, consumed_length);
                    esp32->state = ESP32_SENDING_BIN;
                } else {
                    esp32->at_callback(ESP32_ERROR, NULL, 0, esp32->context);
                    consume_response(esp32, consumed_length);
                    esp32->state = ESP32_IDLE;
                }
                break;
            }

            if(esp32->response_length == ESP32_MAX_BUFFER_SIZE - 1) {
                esp32->at_callback(ESP32_OVERFLOW, NULL, 0, esp32->context);
                esp32->response_length = 0;
                uart_flush(esp32->uart);
                esp32->state = ESP32_IDLE;
                break;
            }

            if(read_in_tick == 0) {
                if(current_time - esp32->last_uart_activity_ms > esp32->timeout_ms) {
                    esp32->at_callback(ESP32_TIMEOUT, NULL, 0, esp32->context);
                    esp32->response_length = 0;
                    esp32->state = ESP32_IDLE;
                }
            }

            break;
        }

        case ESP32_SENDING_BIN:
        {
            uint16_t written = uart_write(esp32->uart, esp32->send_buffer + esp32->total_send, esp32->send_length - esp32->total_send);
            esp32->total_send += written;

            if(written == 0) {
                if(current_time - esp32->last_uart_activity_ms > esp32->timeout_ms) {
                    esp32->at_callback(ESP32_TIMEOUT, NULL, 0, esp32->context);
                    esp32->response_length = 0;
                    esp32->state = ESP32_IDLE;
                }
                break;
            } else {
                esp32->last_uart_activity_ms = HAL_GetTick();
            }

            if(esp32->total_send == esp32->send_length) {
                esp32->state = ESP32_RECEIVING_BIN_SEND_STATUS;
                break;
            }
            break;
        }

        case ESP32_RECEIVING_BIN_SEND_STATUS:
        {

            AtStatus status;
            uint16_t consumed_length;
            if(parse_bin_send_status(esp32->response_buffer, esp32->response_length, &status, &consumed_length)) {
                esp32->at_callback(status == AT_OK ? ESP32_OK : ESP32_ERROR, NULL, 0, esp32->context);
                consume_response(esp32, consumed_length);
                esp32->state = ESP32_IDLE;
                break;
            } 

            if(esp32->response_length == ESP32_MAX_BUFFER_SIZE - 1) {
                esp32->at_callback(ESP32_OVERFLOW, NULL, 0, esp32->context);
                esp32->response_length = 0;
                uart_flush(esp32->uart);
                esp32->state = ESP32_IDLE;
                break;
            }

            if(read_in_tick == 0) {
                if(current_time - esp32->last_uart_activity_ms > esp32->timeout_ms) {
                    esp32->at_callback(ESP32_TIMEOUT, NULL, 0, esp32->context);
                    esp32->response_length = 0;
                    esp32->state = ESP32_IDLE;
                }
            }
            break;
        }

        default:
            break;
    }
}

Esp32TaskStatus esp32_send_at_command_async(Esp32 *esp32, uint8_t *command, uint16_t length, Esp32AtCallback callback, uint32_t timeout_ms) 
{
    if(!esp32 || !command || length == 0 || length > ESP32_MAX_BUFFER_SIZE || timeout_ms == 0) return ESP32_TASK_REJECTED;
    if(!callback) return ESP32_TASK_REJECTED;

    if(esp32->state != ESP32_IDLE) return ESP32_TASK_BUSY;

    memcpy(esp32->send_buffer, command, length);
    esp32->send_length = length;
    esp32->timeout_ms = timeout_ms;
    esp32->last_uart_activity_ms = HAL_GetTick();
    esp32->total_send = 0;
    esp32->state = ESP32_SENDING;
    esp32->at_callback = callback;
    return ESP32_TASK_STARTED;
}

Esp32TaskStatus esp32_send_binary_async(Esp32 *esp32, uint8_t *payload, uint16_t length, Esp32AtCallback callback, uint32_t timeout_ms)
{
    if(!esp32 || payload == NULL || length == 0 || length > ESP32_MAX_BUFFER_SIZE || timeout_ms == 0) return ESP32_TASK_REJECTED;
    if(!callback) return ESP32_TASK_REJECTED;

    if(esp32->state != ESP32_IDLE) return ESP32_TASK_BUSY;

    int16_t cmd_length = snprintf((char *)esp32->cip_send_buffer, sizeof(esp32->cip_send_buffer), "AT+CIPSEND=%d\r\n", length);
    if(cmd_length < 0 || cmd_length > sizeof(esp32->cip_send_buffer)) {
        return ESP32_TASK_REJECTED;
    }
    esp32->cip_send_length = cmd_length;
    esp32->cip_total_send = 0;

    memcpy(esp32->send_buffer, payload, length);
    esp32->send_length = length;
    esp32->timeout_ms = timeout_ms;
    esp32->last_uart_activity_ms = HAL_GetTick();
    esp32->total_send = 0;
    esp32->state = ESP32_INIT_BIN_SEND;
    esp32->at_callback = callback;

    return ESP32_TASK_STARTED;
}

