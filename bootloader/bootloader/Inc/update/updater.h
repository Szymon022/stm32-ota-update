#ifndef UPDATER_H
#define UPDATER_H

#include "flash.h"
#include "socket_client.h"
#include "update/update_request.h"

static const uint8_t UPDATER_MAX_NET_RETRIES = 3;

typedef enum {
    UPDATER_IDLE,

    UPDATER_START_CONNECTING,
    UPDATER_CONNECTING,

    UPDATER_START_SEND_GET_FW_VERSION,
    UPDATER_SENDING_GET_FW_VERSION,
    UPDATER_WAIT_FOR_FW_VERSION_RESPONSE,

    UPDATER_VERIFY_FW_VERSION,

    UPDATER_ERASE_DOWNLOAD_BANK,

    UPDATER_START_SEND_GET_FW_CHUNK,
    UPDATER_SENDING_GET_FW_CHUNK,
    UPDATER_WAIT_FOR_FW_CHUNK,
    UPDATER_SAVE_CHUNK,

    UPDATER_VERIFY_DOWNLOAD_BANK,
    UPDATER_SWAP_DOWNLOAD_AND_APP_BANKS,

    UPDATER_START_DISCONNECTING,
    UPDATER_DISCONNECTING,

    UPDATER_FINISHED,
    UPDATER_ERROR,
    __updater_state_count
} UpdaterState;

typedef enum {
    UPDATER_ERROR_NONE,
    UPDATER_ERROR_NETWORK,
    UPDATER_ERROR_LOGIC,
    UPDATER_ERROR_RESPONSE_TIMEOUT,
    UPDATER_ERROR_IMAGE_TOO_LARGE,
    UPDATER_ERROR_IMAGE_0_SIZE,
    UPDATER_ERROR_IMAGE_CORRUPTED,
    UPDATER_ERROR_APP_SECTOR_CORRUPTED,
    UPDATER_ERROR_FLASH
} UpdaterError;

typedef struct {
    SocketClient *client;
    Uart *logger;
    UpdaterState state;
    UpdaterError error;

    uint8_t copy_retries;
    uint8_t verify_retries;

    FwVersionInfo fw_version_info;

    uint8_t retries;
    uint32_t fw_bytes_received;

    uint8_t fw_chunk[1024];
    uint16_t fw_chunk_length;

    uint8_t request_buffer[64];
    uint16_t request_length;
    uint32_t request_send_timestamp;

    AppBank download_bank;
    uint32_t download_bank_addr;
    uint32_t download_bank_max_len;
} Updater;

bool updater_init(Updater *updater, SocketClient *client, Uart *logger);
void updater_tick(Updater *u);

void updater_start_update(Updater *u);

#endif //UPDATER_H
