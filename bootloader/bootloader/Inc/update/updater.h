#ifndef UPDATER_H
#define UPDATER_H

#include "socket_client.h"

typedef enum {
    UPDATER_IDLE,
    UPDATER_START_CONNECTING,
    UPDATER_CONNECTING,
    UPDATER_START_DISCONNECTING,
    UPDATER_DISCONNECTING,
    UPDATER_FINISHED,
    UPDATER_ERROR,
    __updater_state_count
} UpdaterState;

typedef struct {
    SocketClient *client;
    UpdaterState state;
} Updater;

bool updater_init(Updater *updater, SocketClient *client);
void updater_tick(Updater *u);

void updater_start_update(Updater *u);

#endif //UPDATER_H
