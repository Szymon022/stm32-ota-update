#ifndef CRC_H
#define CRC_H

#include <stdbool.h>
#include <stdint.h>

bool crc_verify(const uint8_t *data, const uint16_t length, const uint16_t crc);
uint16_t crc_create(const uint8_t *data, const uint16_t length);

uint32_t crc32_update(uint32_t crc, const uint8_t *data, uint32_t length);
uint32_t crc32_calc(const uint8_t *data, uint32_t length);

#endif // CRC_H
