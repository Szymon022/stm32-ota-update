#include "esp32_init.h"
#include "esp32.h"
#include <stdio.h>

#define AT_WIFI_CONNECT(ssid, passwd) "AT+CWJAP=\"%s\",\"%s\"\r\n", (ssid), (passwd)
#define AT_TCP_CONNECT(ip, port) "AT+CIPSTART=\"TCP\",\"%s\",%s\r\n", (ip), (port)

static uint8_t AT_STATION_MODE[] = "AT+CWMODE=1\r\n";
#define AT_STATION_MODE_LEN (sizeof(AT_STATION_MODE) - 1)

static uint8_t AT_DISABLE_ECHO[] = "ATE0\r\n";
#define AT_DISABLE_ECHO_LEN (sizeof(AT_DISABLE_ECHO) - 1)

#define MAX_CMD_LENGTH 256
static uint8_t cmd[MAX_CMD_LENGTH];

static void on_echo_disable(Esp32Status status, uint8_t *data, uint16_t length, void *context)
{
    if(!context) return;

    EspInit *init = context;
    if(status == ESP32_OK) {
        init->state = ESP_INIT_ENABLING_STATION_MODE;
    } else {
        init->state = ESP_INIT_ERROR;
    }
}

static void on_station_mode_enable(Esp32Status status, uint8_t *data, uint16_t length, void *context)
{
    if(!context) return;

    EspInit *init = context;
    if(status == ESP32_OK) {
        init->state = ESP_INIT_CONNECTING_WIFI;
    } else {
        init->state = ESP_INIT_ERROR;
    }
}

static void on_wifi_connect(Esp32Status status, uint8_t *data, uint16_t length, void *context)
{
    if(!context) return;

    EspInit *init = context;
    if(status == ESP32_OK) {
        init->state = ESP_INIT_DONE;
    } else {
        init->state = ESP_INIT_ERROR;
    }
}

bool espinit(EspInit *init, Esp32 *esp32, char *wifi_ssid, char *wifi_passwd)
{
    if(!init || !esp32) return false;

    esp32->context = init;

    init->state = ESP_INIT_DISABLING_ECHO;
    init->esp = esp32;
    init->wifi_ssid = wifi_ssid;
    init->wifi_passwd = wifi_passwd;
    return true;
}

void espinit_tick(EspInit *init)
{
    if(!init) return;
    switch(init->state) {
        case ESP_INIT_DISABLING_ECHO:
        {
            Esp32TaskStatus s = esp32_send_at_command_async(init->esp, AT_DISABLE_ECHO, AT_DISABLE_ECHO_LEN, on_echo_disable, 5000);

            if(s == ESP32_TASK_STARTED) {
                init->state = ESP_INIT_WAIT_DISABLING_ECHO;
            } else if(s == ESP32_TASK_REJECTED) {
                init->state = ESP_INIT_ERROR;
            }
            break;
        }

        case ESP_INIT_WAIT_DISABLING_ECHO:
            break;

        case ESP_INIT_ENABLING_STATION_MODE:
        {
            Esp32TaskStatus s = esp32_send_at_command_async(init->esp, AT_STATION_MODE, AT_STATION_MODE_LEN, on_station_mode_enable, 5000);

            if(s == ESP32_TASK_STARTED) {
                init->state = ESP_INIT_WAIT_ENABLING_STATION_MODE;
            } else if(s == ESP32_TASK_REJECTED) {
                init->state = ESP_INIT_ERROR;
            }
            break;
        }

        case ESP_INIT_WAIT_ENABLING_STATION_MODE:
            break;

        case ESP_INIT_CONNECTING_WIFI:
        {
            uint16_t cmd_len = snprintf((char *)cmd, MAX_CMD_LENGTH, AT_WIFI_CONNECT(init->wifi_ssid, init->wifi_passwd));

            Esp32TaskStatus s = esp32_send_at_command_async(init->esp, cmd, cmd_len, on_wifi_connect, 15000);

            if(s == ESP32_TASK_STARTED) {
                init->state = ESP_INIT_WAIT_CONNECTING_WIFI;
            } else if(s == ESP32_TASK_REJECTED) {
                init->state = ESP_INIT_ERROR;
            }
            break;
        }

        case ESP_INIT_WAIT_CONNECTING_WIFI:
            break;

        case ESP_INIT_DONE:
            break;

        case ESP_INIT_ERROR:
            break;
    }
    esp32_tick(init->esp);
}

