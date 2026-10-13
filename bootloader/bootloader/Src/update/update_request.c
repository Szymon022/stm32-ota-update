#include "update/update_request.h"
#include <stdint.h>
#include <string.h>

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

bool parse_fw_version_info(uint8_t *buffer, uint16_t length, FwVersionInfo *fw_info)
{
    if(!buffer || length < 10) return false;

    if(buffer[0] != UPDATE_CMD_GET_FW_VERSION) return false;
    if(buffer[1] != UPDATE_CODE_OK) return false;

    uint32_t *b = (uint32_t *)(buffer + 2);
    if(fw_info) {
        fw_info->version = b[0];
        fw_info->total_size = b[1];
    }

    return true; 
}

bool parse_fw_chunk(uint8_t *buffer, uint16_t length, uint8_t *chunk_bytes, uint16_t *chunk_length)
{
    if(!buffer || length < 4) return false;

    if(buffer[0] != UPDATE_CMD_GET_FW_CHUNK) return false;
    if(buffer[1] != UPDATE_CODE_OK) return false;

    uint16_t payload_length = *(uint16_t *)(buffer + 2);
    
    if(length < payload_length + 4) return false;

    uint8_t *fw_start = buffer + 4;
    if(chunk_bytes) {
        memcpy(chunk_bytes, fw_start, payload_length);
    }
    if(chunk_length) *chunk_length = payload_length;

    return true;
}
