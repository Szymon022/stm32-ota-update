#ifndef PACKET_H
#define PACKET_H

#include "packet_defs.h"
#include <stdbool.h>

bool packet_create_data(Packet *packet, uint8_t *data, uint16_t length, uint8_t sequence_number);
bool packet_create_status(Packet *packet, PacketType type, uint8_t sequence_number);
PacketParseResult packet_parse(uint8_t *bytes, uint16_t length, Packet *packet);
bool packet_from_bytes(uint8_t *bytes, const uint16_t length, Packet *packet);
bool packet_to_bytes(const Packet *packet, uint8_t *bytes, uint16_t max_length, uint16_t *length);
bool packet_get_type(const Packet *packet, PacketType *type); 
bool packet_verify_crc(const Packet *packet);
uint16_t packet_crc16(const Packet *packet);
uint16_t packet_get_size(const Packet *packet);

#endif // PACKET_H
