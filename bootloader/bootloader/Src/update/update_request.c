#include "update/update_request.h"
#include <stdint.h>
#include <string.h>

uint8_t get_version_request(uint8_t *buffer, uint16_t max_length, uint8_t app_bank)
{
    if(!buffer || max_length < 2) return 0;
    if(app_bank != 0 && app_bank != 1) return 0;

    buffer[0] = UPDATE_CMD_GET_FW_VERSION;
    buffer[1] = app_bank;
    return 2;
}

uint8_t get_fw_chunk_request(uint32_t chunk_offset, uint16_t chunk_length, uint8_t app_bank, uint8_t *buffer, uint16_t max_length)
{
    if(!buffer || max_length < 8) return 0;

    buffer[0] = UPDATE_CMD_GET_FW_CHUNK;
    buffer[1] = chunk_offset & 0xFF;
    buffer[2] = (chunk_offset >> 8) & 0xFF;
    buffer[3] = (chunk_offset >> 16) & 0xFF;
    buffer[4] = (chunk_offset >> 24) & 0xFF;
    buffer[5] = chunk_length & 0xFF;
    buffer[6] = (chunk_length >> 8) & 0xFF;
    buffer[7] = app_bank;
    return 8;
}

static uint32_t read_uint32_t_le(uint8_t *bytes)
{
    return (uint32_t)(bytes[0]) |
        (uint32_t)((uint32_t)bytes[1] << 8) |
        (uint32_t)((uint32_t)bytes[2] << 16) |
        (uint32_t)((uint32_t)bytes[3] << 24);
}

bool parse_fw_version_info(uint8_t *buffer, uint16_t length, FwVersionInfo *fw_info)
{
    if(!buffer || length < 14) return false;

    if(buffer[0] != UPDATE_CMD_GET_FW_VERSION) return false;
    if(buffer[1] != UPDATE_CODE_OK) return false;

    uint32_t version = read_uint32_t_le(buffer + 2);
    uint32_t total_size = read_uint32_t_le(buffer + 6);
    uint32_t crc32 = read_uint32_t_le(buffer + 10);
    if(fw_info) {
        fw_info->version = version;
        fw_info->total_size = total_size;
        fw_info->crc32 = crc32;
    }

    return true; 
}

bool parse_fw_chunk(uint8_t *buffer, uint16_t length, uint16_t max_length, uint8_t *chunk_bytes, uint16_t *chunk_length)
{
    if(!buffer || length < 4 || (chunk_bytes && max_length == 0)) return false;

    if(buffer[0] != UPDATE_CMD_GET_FW_CHUNK) return false;
    if(buffer[1] != UPDATE_CODE_OK) return false;

    uint16_t payload_length = (uint16_t)buffer[2] | ((uint16_t)buffer[3] << 8);
 
    if(length < payload_length + 4) return false;
    if(payload_length > max_length) return false;

    uint8_t *fw_start = buffer + 4;
    if(chunk_bytes) {
        memcpy(chunk_bytes, fw_start, payload_length);
    }
    if(chunk_length) *chunk_length = payload_length;

    return true;
}

bool parse_error(uint8_t *buffer, uint16_t length, UpdateCmd *cmd, UpdateStatusCode *status)
{
    if(!buffer || length < 2) return false;

    if(cmd) *cmd = buffer[0];
    if(status) *status = buffer[1];
    return true;
}
