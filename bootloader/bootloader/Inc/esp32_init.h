#ifndef ESP32_INIT_H
#define ESP32_INIT_H

#include <stdbool.h>
#include <stdint.h>
#include "esp32.h"
#include "stm32f4xx_hal.h"

typedef enum {
    ESP_INIT_DISCONNECT,
    ESP_INIT_WAIT_DISCONNECT,
    ESP_INIT_TRIGGER_RESET,
    ESP_INIT_WAIT_RESET,
    ESP_INIT_DISABLING_ECHO,
    ESP_INIT_WAIT_DISABLING_ECHO,
    ESP_INIT_ENABLING_STATION_MODE,
    ESP_INIT_WAIT_ENABLING_STATION_MODE,
    ESP_INIT_CONNECTING_WIFI,
    ESP_INIT_WAIT_CONNECTING_WIFI,
    ESP_INIT_ENABLE_UPDATE_TIME,
    ESP_INIT_WAIT_ENABLE_UPDATE_TIME,
    ESP_INIT_APPLYING_CA_CONFIG,
    ESP_INIT_WAIT_APPLYING_CA_CONFIG,
    ESP_INIT_DONE,
    ESP_INIT_ERROR
} EspInitState;

typedef struct {
    EspInitState state;
    Esp32 *esp;

    uint32_t last_reset_time_ms;
    GPIO_TypeDef *enable_port;
    uint16_t enable_pin;
    bool triggering_reset;
    uint8_t ready_buffer[16];
    uint8_t ready_size;

    bool check_is_global_time_enabled;
    uint32_t last_timestamp_ms;
    uint8_t time_retry_counter;
    bool time_query_pending;

    char *wifi_ssid;
    char *wifi_passwd;
} EspInit;

bool espinit(EspInit *init, Esp32 *esp32, char *wifi_ssid, char *wifi_passwd, GPIO_TypeDef *enable_port, uint16_t enable_pin);
void espinit_tick(EspInit *init);

#endif //ESP32_INIT_H
