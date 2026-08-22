#include "packet.h"
#include <stdlib.h>

bool packet_create(const uint8_t *bytes, const uint16_t length, Packet *packet)
{
    if(!bytes || !packet || length < 5) return false;

    uint8_t type = bytes[0];
    uint16_t data_length = *(uint16_t *)(bytes + 1);

    uint8_t header_size = sizeof(packet->type) + sizeof(packet->length);

    if(length != header_size + data_length + sizeof(packet->crc)) {
        return false;
    }

    packet->type = type;
    packet->length = data_length;
    if(data_length == 0) {
        packet->data = NULL;
    } else {
        packet->data = &bytes[header_size];
    }

    uint16_t crc_offset = header_size + data_length;
    packet->crc = *(uint16_t *)(bytes + crc_offset);

    return true;
}

bool packet_get_type(const Packet *packet, PacketType *type) 
{
    if(!packet) return false;

    PacketType t;
    switch (packet->type) {
    case 0:
        t = ACK;
        break;
    case 1:
        t = NACK;
        break;
    case 2:
        t = RESEND;
        break;
    case 3:
        t = CMD;
        break;
    case 4:
        t = DATA;
        break;

    default:
        t = UNDEFINED;
        break;
    }

    if(type) {
        *type = t;
    }

    return true;
}

bool packet_verify_crc(const Packet *packet)
{
    return true;
}
