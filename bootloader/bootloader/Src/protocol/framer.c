#include "framer.h"
#include "packet.h"
#include <string.h>

#define BUFFER_SHIFT_LEFT(buffer, length, n) memmove((buffer), (buffer) + (n), (length) - (n))

static void framer_drop(Framer *framer, uint16_t n);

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
    if(!framer || !packet) return false;

    while(framer->length > 0) {
        uint16_t skip = 0;
        while(skip < framer->length && framer->buffer[skip] != (PACKET_SYNC_BYTES & 0xFF)) {
            skip++;
        }
        if(skip > 0) framer_drop(framer, skip);
        if(framer->length == 0) return false;

        switch(packet_parse(framer->buffer, framer->length, packet)) {
            case PACKET_PARSE_INCOMPLETE: 
            {
                return false;
            }

            case PACKET_PARSE_INVALID:
            {
                framer_drop(framer, 1);
                continue;
            }

            case PACKET_PARSE_OK:
            {
                if(packet_verify_crc(packet)) return true;
                framer_drop(framer, 1);
                continue;
            }
        }
    }
    return false;
}
bool framer_consume_packet(Framer *framer)
{
    Packet packet;
    if(!framer_get_packet(framer, &packet)) return false;

    uint16_t packet_size = packet_get_size(&packet);
    framer_drop(framer, packet_size);
    return true;
}

static void framer_drop(Framer *framer, uint16_t n)
{
    if(n > framer->length) {
        n = framer->length;
    }

    memmove(framer->buffer, framer->buffer + n, framer->length - n);
    framer->length -= n;
    framer->buffer[framer->length] = '\0';
}
