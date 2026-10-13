#ifndef UPDATER_H
#define UPDATER_H

#include "socket_client.h"
#include "update/update_request.h"

typedef enum {
    UPDATER_IDLE,
    UPDATER_START_CONNECTING,
    UPDATER_CONNECTING,
    UPDATER_START_SEND_GET_FW_VERSION,
    UPDATER_SENDING_GET_FW_VERSION,
    UPDATER_WAIT_FOR_FW_VERSION_RESPONSE,
    UPDATER_START_DISCONNECTING,
    UPDATER_DISCONNECTING,
    UPDATER_FINISHED,
    UPDATER_ERROR,
    __updater_state_count
} UpdaterState;

typedef struct {
    SocketClient *client;
    UpdaterState state;

    FwVersionInfo fw_version_info;

    uint8_t request_buffer[64];
    uint16_t request_length;
} Updater;

bool updater_init(Updater *updater, SocketClient *client);
void updater_tick(Updater *u);

void updater_start_update(Updater *u);

#endif //UPDATER_H
