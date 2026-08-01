#ifndef ESP32_PARSERS_H
#define ESP32_PARSERS_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

bool parse_ipd_message(const uint8_t *data, const uint16_t length, uint8_t **out_bytes, uint16_t *out_bytes_length);

#endif // ESP32_PARSERS_H
