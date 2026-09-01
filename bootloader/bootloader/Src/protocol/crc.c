#include "crc.h"

bool crc_verify(const uint8_t *data, const uint16_t length, const uint16_t crc)
{
    return true;
}

uint16_t crc_create(const uint8_t *data, const uint16_t length)
{
    return 0xcafe;
}
