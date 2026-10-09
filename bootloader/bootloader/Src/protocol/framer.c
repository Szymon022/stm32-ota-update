#include "framer.h"
#include "packet.h"
#include <string.h>

#define BUFFER_SHIFT_LEFT(buffer, length, n) memmove((buffer), (buffer) + (n), (length) - (n))

bool framer_init(Framer *framer)
{
    if(!framer) return false;

    framer->length = 0;
    framer->buffer[framer->length] = '\0';

    return true;
}

bool framer_feed_bytes(Framer *framer, uint8_t *bytes, uint16_t length)
{
    if(!framer || !bytes) return false;
    if(length > FRAMER_SPACE_LEFT(framer)) return false;

    memcpy(framer->buffer + framer->length, bytes, length);
    framer->length += length;
    framer->buffer[framer->length] = '\0';

    return true;
}

bool framer_get_packet(Framer *framer, Packet *packet)
{
    if(!framer) return false;

    if(!packet_from_bytes(framer->buffer, framer->length, packet)) {
        return false;
    }

    return true;
}

bool framer_consume_packet(Framer *framer)
{
    Packet packet;
    if(!framer_get_packet(framer, &packet)) return false;

    uint16_t packet_size = packet_get_size(&packet);
    
    uint16_t bytes_left = framer->length - packet_size;
    memmove(framer->buffer, framer->buffer + packet_size, bytes_left);
    framer->length -= packet_size;

    return true;
}
