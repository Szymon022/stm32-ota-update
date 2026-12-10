#ifndef UPDATE_REQUEST_H
#define UPDATE_REQUEST_H

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    UPDATE_CMD_GET_FW_VERSION,
    UPDATE_CMD_GET_FW_CHUNK,
    UPDATE_CMD_UNKNOWN
} UpdateCmd;

typedef enum {
    UPDATE_CODE_OK,
    UPDATE_CODE_ERR,
} UpdateStatusCode;

typedef struct {
    uint32_t version;
    uint32_t total_size;
    uint32_t crc32;
} FwVersionInfo;

uint8_t get_version_request(uint8_t *buffer, uint16_t max_length, uint8_t app_bank);
uint8_t get_fw_chunk_request(uint32_t chunk_offset, uint16_t chunk_length, uint8_t app_bank, uint8_t *buffer, uint16_t max_length);

bool parse_fw_version_info(uint8_t *buffer, uint16_t length, FwVersionInfo *fw_info);
bool parse_fw_chunk(uint8_t *buffer, uint16_t length, uint16_t max_length, uint8_t *chunk_bytes, uint16_t *chunk_length);
bool parse_error(uint8_t *buffer, uint16_t length, UpdateCmd *cmd, UpdateStatusCode *status);

#endif // UPDATE_REQUEST_H

