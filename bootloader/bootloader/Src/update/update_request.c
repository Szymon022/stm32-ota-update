#include "update/update_request.h"

uint8_t get_version_request(uint8_t *buffer, uint16_t max_length)
{
    if(!buffer || max_length < 1) return 0;

    buffer[0] = UPDATE_CMD_GET_FW_VERSION;
    return 1;
}

uint8_t get_fw_chunk_request(uint32_t chunk_offset, uint8_t chunk_length, uint8_t *buffer, uint16_t max_length)
{
    if(!buffer || max_length < 0) return 0;

    buffer[0] = UPDATE_CMD_GET_FW_CHUNK;
    buffer[1] = (chunk_offset >> 24) & 0xFF;
    buffer[2] = (chunk_offset >> 16) & 0xFF;
    buffer[3] = (chunk_offset >> 8) & 0xFF;
    buffer[4] = (chunk_offset) & 0xFF;
    buffer[5] = chunk_length;
    return 6;
}
