#include "crc.h"

bool crc_verify(const uint8_t *data, const uint16_t length, const uint16_t crc)
{
    return crc_create(data, length) == crc;
}

// Variant: CRC-16/CCITT-FALSE
// Polynomial: 0x1021, Initial Value: 0xFFFF
uint16_t crc_create(const uint8_t *data, uint16_t length)
{
if (!data || length == 0) return 0;

    uint16_t crc = 0xFFFF;

    for (uint16_t i = 0; i < length; i++) {
        crc ^= (uint16_t)(data[i] << 8);
        
        for (uint8_t bit = 0; bit < 8; bit++) {
            if (crc & 0x8000) {
                crc = (crc << 1) ^ 0x1021;
            } else {
                crc = (crc << 1);
            }
        }
    }
    
    return crc;
}

