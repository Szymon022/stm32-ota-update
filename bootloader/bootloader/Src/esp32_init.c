#include "esp32_init.h"
#include "esp32.h"
#include "socket_client.h"
#include <stdio.h>

#define AT_WIFI_CONNECT(ssid, passwd) "AT+CWJAP=\"%s\",\"%s\"\r\n", (ssid), (passwd)
#define AT_TCP_CONNECT(ip, port) "AT+CIPSTART=\"TCP\",\"%s\",%s\r\n", (ip), (port)

#define MAX_CMD_LENGTH 256
static char cmd[MAX_CMD_LENGTH];

bool esp_disable_echo(Esp32 *esp32)
{
    if(!esp32) return false;

    Esp32TaskStatus task_status;
    do {
        task_status = esp32_send_at_command_async(esp32, (uint8_t *)"ATE0\r\n", 6, 5000);
        esp32_tick(esp32);
    } while(task_status == ESP32_TASK_BUSY);

    if(task_status == ESP32_TASK_REJECTED) return false;

    Esp32SendStatus send_status;
    while(!esp32_is_send_complete(esp32, &send_status)) {
        esp32_tick(esp32);
    }

    if(send_status != ESP32_SEND_OK) return false;

    do {
        task_status = esp32_receive_at_response_async(esp32, 5000);
        esp32_tick(esp32);
    } while(task_status == ESP32_TASK_BUSY);

    if(task_status == ESP32_TASK_REJECTED) return false;

    Esp32ResponseStatus response_status;
    while(!esp32_is_response_ready(esp32, &response_status)) {
        esp32_tick(esp32);
    }

    if(response_status != ESP32_RESPONSE_OK) return false;

    return true;
}

bool esp_connect_wifi(Esp32 *esp32, const char *ssid, const char *passwd) {
    if(!esp32 || !ssid || !passwd) return false;


    snprintf(cmd, MAX_CMD_LENGTH, AT_WIFI_CONNECT(ssid, passwd));

    Esp32TaskStatus task_status;
    do {
        task_status = esp32_send_at_command_async(esp32, (uint8_t *)cmd, strlen(cmd), 5000);
        esp32_tick(esp32);
    } while(task_status == ESP32_TASK_BUSY);

    if(task_status == ESP32_TASK_REJECTED) return false;

    Esp32SendStatus send_status;
    while(!esp32_is_send_complete(esp32, &send_status)) {
        esp32_tick(esp32);
    }

    if(send_status != ESP32_SEND_OK) return false;

    do {
        task_status = esp32_receive_at_response_async(esp32, 5000);
        esp32_tick(esp32);
    } while(task_status == ESP32_TASK_BUSY);

    if(task_status == ESP32_TASK_REJECTED) return false;

    Esp32ResponseStatus response_status;
    while(!esp32_is_response_ready(esp32, &response_status)) {
        esp32_tick(esp32);
    }

    if(response_status != ESP32_RESPONSE_OK) return false;

    return true;
}

bool connect_tcp(SocketClient *client, const char *ip, const char *port)
{
    if(!client || !ip || !port) return false;

    if(socket_is_connected(client)) return true;

    SocketTaskStatus task_status;
    do {
        task_status = socket_connect(client, ip, port);
        socket_tick(client);
    } while(task_status == SOCKET_TASK_BUSY);

    if(task_status == SOCKET_TASK_REJECTED) return false;

    while(client->connection_state != SOCKET_CONNECTED && client->connection_state != SOCKET_DISCONNECTED) {
        socket_tick(client);
    }

    return socket_is_connected(client);
}
