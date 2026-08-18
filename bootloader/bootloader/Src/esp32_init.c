#include "esp32_init.h"
#include <stdio.h>

#define AT_WIFI_CONNECT(ssid, passwd) "AT+CWJAP=\"%s\",\"%s\"\r\n", (ssid), (passwd)
#define AT_TCP_CONNECT(ip, port) "AT+CIPSTART=\"TCP\",\"%s\",%s\r\n", (ip), (port)

#define MAX_CMD_LENGTH 256
static char cmd[MAX_CMD_LENGTH];

static bool esp_connect_wifi(EspInit *init, const char *ssid, const char *passwd) {
    if(!init || !init->esp) return false;
    if(!ssid || !passwd) return false;

    snprintf(cmd, MAX_CMD_LENGTH, AT_WIFI_CONNECT(ssid, passwd));

    Esp32Status status = esp32_send_at_command(init->esp, (uint8_t *)cmd, strlen(cmd));

    if(status == ESP32_STATUS_OK) {
        return true;
    } else if (status == ESP32_STATUS_PENDING) {
        return false;
    } else {
        init->state = ESP_INIT_ERROR;
        return false;
    }
}

static bool esp_connect_tcp(EspInit *init, const char *host, const char *port) {
    if(!init || !init->esp) return false;
    if(!host || !port) return false;

    snprintf(cmd, MAX_CMD_LENGTH, AT_TCP_CONNECT(host, port));

    Esp32Status status = esp32_send_at_command(init->esp, (uint8_t *)cmd, strlen(cmd));

    if(status == ESP32_STATUS_OK) {
        return true;
    } else if(status == ESP32_STATUS_PENDING) {
        return false;
    } else {
        init->state = ESP_INIT_ERROR;
        return false;
    }
}

void esp_init_tick(EspInit *init) {
    if(!init || !init->esp) return;    
    esp32_tick(init->esp);

    switch(init->state) {
        case ESP_CREATED:
            if(!esp_connect_wifi(init, init->wifi_ssid, init->wifi_passwd)) {
                break;
            }
            if(init->state == ESP_INIT_ERROR) {
                break;
            }
            init->state = ESP_WIFI_CONNECTING;
            break;

        case ESP_WIFI_CONNECTING: 
        {
            Esp32Status status = esp32_receive_at_response(init->esp, NULL, NULL);

            if(status == ESP32_STATUS_OK) {
                init->state = ESP_TCP_CONNECT;
                break;
            } else if(status == ESP32_STATUS_PENDING) {
                break;
            } else {
                init->state = ESP_INIT_ERROR;
                break;
            }
            break;
        }

        case ESP_TCP_CONNECT:
        {
            if(!esp_connect_tcp(init, init->host, init->port)) {
                break;
            }
            if(init->state == ESP_INIT_ERROR) {
                break;
            }
            init->state = ESP_TCP_CONNECTING;
            break;
        }

        case ESP_TCP_CONNECTING:
        {
            Esp32Status status = esp32_receive_at_response(init->esp, NULL, NULL);

            if(status == ESP32_STATUS_OK) {
                init->state = ESP_INITIALIZED;
                break;
            } else if(status == ESP32_STATUS_PENDING) {
                break;
            } else {
                init->state = ESP_INIT_ERROR;
                break;
            }
            break;
        }

        case ESP_INITIALIZED:
            break;
        
        case ESP_INIT_ERROR:
            break;
    }
}

bool esp_is_initialized(EspInit *init) {
    if(!init) return false;

    return init->state == ESP_INITIALIZED;
}

bool esp_is_init_error(EspInit *init) {
    if(!init) return false;

    return init->state == ESP_INIT_ERROR;
}
