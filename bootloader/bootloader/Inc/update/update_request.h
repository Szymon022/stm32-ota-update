#ifndef UPDATE_REQUEST_H
#define UPDATE_REQUEST_H

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    UPDATE_CMD_GET_FW_VERSION,
    UPDATE_CMD_GET_FW_CHUNK
} UpdateCmd;

typedef enum {
    UPDATE_CODE_OK,
    UPDATE_CODE_ERR
} UpdateStatusCode;

uint8_t get_version_request(uint8_t *buffer, uint16_t max_length);
uint8_t get_fw_chunk_request(uint32_t chunk_offset, uint8_t chunk_length, uint8_t *buffer, uint16_t max_length);

#endif // UPDATE_REQUEST_H

