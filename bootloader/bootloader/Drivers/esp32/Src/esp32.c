#include "esp32.h"

bool esp32_init(Esp32 *esp32, SerialModem *modem) {
    if(esp32 == NULL || modem == NULL) return false;

    esp32->modem = modem;
    esp32->state = ESP32_EXITTING_PASSTHROUGH_MODE;

    return true;
}

void esp32_tick(Esp32 *esp32) {

    switch(esp32->state) {
        case ESP32_EXITTING_PASSTHROUGH_MODE:
            // TODO: actually exit passthrough mode
            esp32->state = ESP32_STATE_AT;
            break;

        default: 
            // TODO: Handle unknown states
            esp32->state = ESP32_STATE_AT;
            break;
    }
}

bool esp32_enable_passthrough(Esp32 *esp32) {
    if(esp32 == NULL || esp32->state != ESP32_STATE_AT) return;

    esp32->state = ESP32_ENABLING_WIFI_MODE;
    return true;
}

bool esp32_exit_passthrough(Esp32 *esp32) {
    if(esp32 == NULL || esp32->state != ESP32_STATE_PASSTHROUGH) return false;

    esp32->state = ESP32_EXITTING_PASSTHROUGH_MODE;
    return true;
}

