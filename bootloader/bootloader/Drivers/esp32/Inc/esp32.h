#ifndef ESP32_H
#define ESP32_H

#include "serial_modem.h"

typedef enum {
    ESP32_STATE_ERROR,
    ESP32_STATE_AT,
    ESP32_STATE_PASSTHROUGH,

    ESP32_RECEIVING_AT_RESPONSE,

    ESP32_ENABLING_WIFI_MODE,
    ESP32_CONNECTING_TO_WIFI,
    ESP32_CONNECTING_TO_SERVER,
    ESP32_ENABLING_PASSTHROUGH_RECEIVING_MODE,
    ESP32_ENTERING_PASSTHROUGH_SENDING_MODE,
    ESP32_EXITTING_PASSTHROUGH_MODE
} Esp32State;


typedef struct {
    Esp32State state;

    SerialModem *modem;
} Esp32;

bool esp32_init(Esp32 *esp32, SerialModem *modem);
void esp32_tick(Esp32 *esp32);

bool esp32_enable_passthrough(Esp32 *esp32);
bool esp32_exit_passthrough(Esp32 *esp32);

#endif // ESP32_H
