#ifndef PACKET_DEFS_H
#define PACKET_DEFS_H

#include <stdint.h>

#define PACKET_SYNC_BYTES (uint16_t)0xaa55

#define PACKET_HEADER_BYTES 6 // sync_bytes(2) + type(1) + sequence_number(1) + length(2)
#define PACKET_CRC_BYTES 2
#define PACKET_MAX_DATA_LENGTH 1100

typedef enum {
    PACKET_PARSE_OK,
    PACKET_PARSE_INCOMPLETE,
    PACKET_PARSE_INVALID,
} PacketParseResult;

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
