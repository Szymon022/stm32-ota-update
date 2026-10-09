#ifndef ESP32_INIT_H
#define ESP32_INIT_H

#include <stdbool.h>
#include <stdint.h>
#include "esp32.h"

typedef enum {
    ESP_INIT_DISABLING_ECHO,
    ESP_INIT_WAIT_DISABLING_ECHO,
    ESP_INIT_ENABLING_STATION_MODE,
    ESP_INIT_WAIT_ENABLING_STATION_MODE,
    ESP_INIT_CONNECTING_WIFI,
    ESP_INIT_WAIT_CONNECTING_WIFI,
    ESP_INIT_DONE,
    ESP_INIT_ERROR
} EspInitState;

typedef struct {
    EspInitState state;
    Esp32 *esp;

    char *wifi_ssid;
    char *wifi_passwd;
} EspInit;

bool espinit(EspInit *init, Esp32 *esp32, char *wifi_ssid, char *wifi_passwd);
void espinit_tick(EspInit *init);

#endif //ESP32_INIT_H
