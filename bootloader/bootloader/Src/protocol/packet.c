#include "packet.h"
#include <stdlib.h>
#include <string.h>
#include "crc.h"
#include "packet_defs.h"

#define MAX_CRC_BUFFER 512
static uint8_t crc_calculate_buffer[MAX_CRC_BUFFER];

bool packet_create_status(Packet *packet, PacketType type)
{
    if(!packet) return false;

    packet->type = type;
    packet->length = 0;
    packet->data = NULL;

    uint16_t length;
    if(!packet_to_bytes(packet, crc_calculate_buffer, MAX_CRC_BUFFER, &length)) {
        return false;
    }

    // calculate crc of whole packet except the crc field
    packet->crc = crc_create(crc_calculate_buffer, length - sizeof(packet->crc));
    return true;
}

bool packet_create_data(Packet *packet, uint8_t *data, uint16_t length) 
{
    if(!packet || !data || length == 0) return false;

    packet->type = DATA;
    packet->length = length;
    packet->data = data;

    uint16_t packet_length;
    if(!packet_to_bytes(packet, crc_calculate_buffer, MAX_CRC_BUFFER, &packet_length)) {
        return false;
    }

    // calculate crc of whole packet except the crc field
    packet->crc = crc_create(crc_calculate_buffer, packet_length - sizeof(packet->crc));

    return true;
}

bool packet_from_bytes(const uint8_t *bytes, const uint16_t length, Packet *packet)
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



bool packet_to_bytes(const Packet *packet, uint8_t *bytes, uint16_t max_length, uint16_t *length)
{
    if(!packet || !bytes || !length) return false;

    uint16_t packet_size = packet_get_size(packet);
    if(packet_size > max_length) return false;
    *length = packet_size;

    uint16_t write_offset = 0;

    bytes[write_offset++] = packet->type;

    uint8_t *length_bytes = (uint8_t *)(&packet->length);
    // little endian
    bytes[write_offset++] = length_bytes[0];
    bytes[write_offset++] = length_bytes[1];

    memcpy(&bytes[write_offset] , packet->data, packet->length);
    write_offset += packet->length;

    uint8_t *crc_bytes = (uint8_t *)(&packet->crc);
    // little endian
    bytes[write_offset++] = crc_bytes[0];
    bytes[write_offset] = crc_bytes[1];

    return true;
}

uint16_t packet_get_size(const Packet *packet) 
{
    if(!packet) return 0;

    return sizeof(packet->type) + sizeof(packet->length) + sizeof(packet->crc) + packet->length;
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
        t = RESEND;
        break;
    case 2:
        t = CMD;
        break;
    case 3:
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
