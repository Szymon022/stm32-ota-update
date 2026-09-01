#ifndef PACKET_DEFS_H
#define PACKET_DEFS_H

#include <stdint.h>

#define PACKET_SYNC_BYTES (uint16_t)0xaa55

typedef enum {
    ACK,
    RESEND,
    CMD,
    DATA,
    UNDEFINED
} PacketType;

typedef struct {
    uint16_t sync_bytes;
    uint8_t type;
    uint8_t sequence_number;
    uint16_t length;
    uint8_t *data;
    uint16_t crc;
} Packet;

#endif // PACKET_DEFS_H
