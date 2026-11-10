#include "packet.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "crc.h"
#include "packet_defs.h"

#define MAX_CRC_BUFFER (2*1024 + 20)
static uint8_t crc_calculate_buffer[MAX_CRC_BUFFER];

#define PACKET_HEADER_SIZE(packet) (sizeof((packet)->sync_bytes) + sizeof((packet)->type) + sizeof((packet)->sequence_number) + sizeof((packet)->length))

bool packet_create_status(Packet *packet, PacketType type, uint8_t sequence_number)
{
    if(!packet) return false;

    packet->sync_bytes = PACKET_SYNC_BYTES;
    packet->type = type;
    packet->sequence_number = sequence_number;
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

bool packet_create_data(Packet *packet, uint8_t *data, uint16_t length, uint8_t sequence_number) 
{
    if(!packet || !data || length == 0) return false;

    packet->sync_bytes = PACKET_SYNC_BYTES;
    packet->type = DATA;
    packet->sequence_number = sequence_number;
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

PacketParseResult packet_parse(uint8_t *bytes, uint16_t length, Packet *packet)
{
    if(!bytes || !packet) return PACKET_PARSE_INVALID;
    if(length < 2) return PACKET_PARSE_INCOMPLETE;

    uint16_t sync = (uint16_t)(bytes[0] | ((uint16_t)bytes[1] << 8));
    if(sync != PACKET_SYNC_BYTES) return PACKET_PARSE_INVALID;

    if(length < PACKET_HEADER_BYTES) return PACKET_PARSE_INCOMPLETE;

    uint16_t data_length = (uint16_t)(bytes[4] | ((uint16_t)bytes[5] << 8));
    if(data_length > PACKET_MAX_DATA_LENGTH) return PACKET_PARSE_INVALID;

    uint16_t total_bytes = PACKET_HEADER_BYTES + data_length + PACKET_CRC_BYTES;
    if(length < total_bytes) return PACKET_PARSE_INCOMPLETE;

    packet->sync_bytes      = sync;
    packet->type            = bytes[2];
    packet->sequence_number = bytes[3];
    packet->length          = data_length;
    packet->data            = data_length > 0 ? &bytes[PACKET_HEADER_BYTES] : NULL;
    packet->crc             = (uint16_t)(bytes[total_bytes - 2] | ((uint16_t)bytes[total_bytes - 1] << 8));
    return PACKET_PARSE_OK;
}

bool packet_from_bytes(uint8_t *bytes, const uint16_t length, Packet *packet)
{
    return packet_parse(bytes, length, packet) == PACKET_PARSE_OK;
}

bool packet_to_bytes(const Packet *packet, uint8_t *bytes, uint16_t max_length, uint16_t *length)
{
    if(!packet || !bytes || !length) return false;

    uint16_t packet_size = packet_get_size(packet);
    if(packet_size > max_length) return false;
    *length = packet_size;

    uint16_t write_offset = 0;

    uint8_t *sync_bytes = (uint8_t *)(&packet->sync_bytes);
    // little endian
    bytes[write_offset++] = sync_bytes[0];
    bytes[write_offset++] = sync_bytes[1];

    bytes[write_offset++] = packet->type;
    bytes[write_offset++] = packet->sequence_number;

    uint8_t *length_bytes = (uint8_t *)(&packet->length);
    // little endian
    bytes[write_offset++] = length_bytes[0];
    bytes[write_offset++] = length_bytes[1];

    if(packet->data) {
        memcpy(&bytes[write_offset] , packet->data, packet->length);
    }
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

    return PACKET_HEADER_SIZE(packet) + packet->length + sizeof(packet->crc);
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
    uint16_t length;
    if(!packet_to_bytes(packet, crc_calculate_buffer, MAX_CRC_BUFFER, &length)) return false;

    return crc_verify(crc_calculate_buffer, length - sizeof(packet->crc), packet->crc);
}

