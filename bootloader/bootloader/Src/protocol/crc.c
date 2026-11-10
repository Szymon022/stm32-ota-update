#include "crc.h"

bool crc_verify(const uint8_t *data, const uint16_t length, const uint16_t crc)
{
    return crc_create(data, length) == crc;
}

// crc.c
// CRC-16/CCITT-FALSE: poly 0x1021, init 0xFFFF, no reflection, no final XOR
uint16_t crc16_update(uint16_t crc, const uint8_t *data, uint16_t length)
{
    if (!data) return crc;

    for (uint16_t i = 0; i < length; i++) {
        crc ^= (uint16_t)((uint16_t)data[i] << 8);
        for (uint8_t bit = 0; bit < 8; bit++) {
            crc = (crc & 0x8000u) ? (uint16_t)((crc << 1) ^ 0x1021u)
                                  : (uint16_t)(crc << 1);
        }
    }
    return crc;
}

uint16_t crc_create(const uint8_t *data, uint16_t length)
{
    return crc16_update(CRC16_INIT, data, length);
}

// VARIANT: zlib, ethernet, PNG one
uint32_t crc32_update(uint32_t crc, const uint8_t *data, uint32_t length)
{
    crc = ~crc;
    for (uint32_t i = 0; i < length; i++) {
        crc ^= data[i];
        for (uint8_t bit = 0; bit < 8; bit++) {
            if (crc & 1) crc = (crc >> 1) ^ 0xEDB88320u;
            else         crc >>= 1;
        }
    }
    return ~crc;
}

uint32_t crc32_calc(const uint8_t *data, uint32_t length)
{
    return crc32_update(0, data, length);
}

