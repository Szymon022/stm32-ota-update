#include "update/updater.h"
#include "socket_client.h"
#include "secrets.h"

static void state_wait(Updater *u)
{
    (void)u;
}

static void state_start_connecting(Updater *u)
{
    SocketTaskStatus status = socket_connect(u->client, OTA_SERVER_IP, OTA_SERVER_PORT);
    if(status == SOCKET_TASK_REJECTED) {
        u->state = UPDATER_ERROR;
    } else if(status == SOCKET_TASK_STARTED) {
        u->state = UPDATER_CONNECTING;
    }
}

static void state_start_disconnecting(Updater *u)
{
    SocketTaskStatus status = socket_disconnect(u->client);
    if(status == SOCKET_TASK_REJECTED) {
        u->state = UPDATER_ERROR;
    } else if(status == SOCKET_TASK_STARTED) {
        u->state = UPDATER_DISCONNECTING;
    }
}

static void on_connection_status_change(bool is_connected, void *context)
{
    if(!context) return;
    Updater *u = context;

    if(is_connected && u->state == UPDATER_CONNECTING) {
        //todo: move to fw version fetch
        u->state = UPDATER_START_DISCONNECTING;
    } else if(!is_connected) {
        if(u->state == UPDATER_DISCONNECTING) {
            u->state = UPDATER_FINISHED;
        } else {
            u->state = UPDATER_IDLE;
        }
    }
}

typedef void (*UpdaterStateHandler)(Updater *updater);

static UpdaterStateHandler handlers[] = {
    [UPDATER_IDLE] = state_wait,
    [UPDATER_START_CONNECTING] = state_start_connecting,
    [UPDATER_CONNECTING] = state_wait,
    [UPDATER_START_DISCONNECTING] = state_start_disconnecting,
    [UPDATER_DISCONNECTING] = state_wait,
    [UPDATER_FINISHED] = state_wait,
    [UPDATER_ERROR] = state_wait
};

bool updater_init(Updater *updater, SocketClient *client)
{
    if(!updater || !client) return false;

    updater->client = client;
    updater->client->context = updater;
    updater->client->connection_callback = on_connection_status_change;
    updater->state = UPDATER_IDLE;
    return true;
}

void updater_tick(Updater *u)
{
    if(!u || u->state >= __updater_state_count) return;
    handlers[u->state](u);
}

void updater_start_update(Updater *u)
{
    if(!u) return;
    u->state = UPDATER_START_CONNECTING;
}

