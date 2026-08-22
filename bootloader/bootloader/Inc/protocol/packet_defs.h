#ifndef PACKET_DEFS_H
#define PACKET_DEFS_H

#include <stdint.h>

typedef enum {
    ACK,
    NACK,
    RESEND,
    CMD,
    DATA,
    UNDEFINED
} PacketType;

typedef struct {
    uint8_t type;
    uint16_t length;
    uint8_t *data;
    uint16_t crc;
} Packet;

#endif // PACKET_DEFS_H
