#ifndef PACKET_H
#define PACKET_H

#include "packet_defs.h"
#include <stdbool.h>

bool packet_create(const uint8_t *bytes, const uint16_t length, Packet *packet);
bool packet_get_type(const Packet *packet, PacketType *type); 
bool packet_verify_crc(const Packet *packet);

#endif // PACKET_H
