#ifndef ESP32_INIT_H
#define ESP32_INIT_H

#include <stdbool.h>
#include <stdint.h>
#include "esp32.h"

typedef enum {
    ESP_CREATED = 0,
    ESP_WIFI_CONNECTING,
    ESP_TCP_CONNECT,
    ESP_TCP_CONNECTING,
    ESP_INITIALIZED,
    ESP_INIT_ERROR
} EspInitState;

typedef struct {
    Esp32 *esp;
    EspInitState state;
    const char *wifi_ssid;
    const char *wifi_passwd;
    const char *host;
    const char *port;
} EspInit;

void esp_init_tick(EspInit *init);
bool esp_is_initialized(EspInit *init);
bool esp_is_init_error(EspInit *init);

#endif //ESP32_INIT_H
