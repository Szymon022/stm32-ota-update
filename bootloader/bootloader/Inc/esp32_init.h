#ifndef ESP32_INIT_H
#define ESP32_INIT_H

#include <stdbool.h>
#include <stdint.h>
#include "esp32.h"
#include "socket_client.h"

bool esp_disable_echo(Esp32 *esp32);
bool esp_connect_wifi(Esp32 *esp, const char *wifi_ssid, const char *wifi_passwd);
bool connect_tcp(SocketClient *client, const char *ip, const char *port);

#endif //ESP32_INIT_H
