#ifndef FRAMER_H
#define FRAMER_H

#include <stdint.h>
#include <stdbool.h>
#include "packet_defs.h"

#define FRAMER_BUFFER_MAX_SIZE (1024*2)
#define FRAMER_SPACE_LEFT(framer) ((FRAMER_BUFFER_MAX_SIZE - 1) - (framer)->length)

typedef struct {
    uint8_t buffer[FRAMER_BUFFER_MAX_SIZE];
    uint16_t length;
} Framer;

bool framer_init(Framer *framer);
bool framer_feed_bytes(Framer *framer, uint8_t *bytes, uint16_t length);
bool framer_get_packet(Framer *framer, Packet *packet);
bool framer_consume_packet(Framer *framer);

#endif //FRAMER_H
