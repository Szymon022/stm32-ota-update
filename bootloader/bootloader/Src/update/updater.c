#include "update/updater.h"
#include "socket_client.h"
#include "secrets.h"
#include "update/update_request.h"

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

static void on_get_fw_version_send(SocketStatus status, void *context)
{
    if(!context) return;
    Updater *u = context;

    if(status == SOCKET_STATUS_OK) {
        u->state = UPDATER_WAIT_FOR_FW_VERSION_RESPONSE;
    } else {
        u->state = UPDATER_ERROR;
    }
}

static void state_start_get_fw_version(Updater *u)
{
    u->request_length = get_version_request(u->request_buffer, sizeof(u->request_buffer));
    if(u->request_length == 0) {
        u->state = UPDATER_ERROR;
    }
    SocketTaskStatus status = socket_send(u->client, u->request_buffer, u->request_length, on_get_fw_version_send);
    if(status == SOCKET_TASK_REJECTED) {
        u->state = UPDATER_ERROR;
    } else if(status == SOCKET_TASK_STARTED) {
        u->state = UPDATER_SENDING_GET_FW_VERSION;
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

static void on_data_received(SocketStatus status, uint8_t *data, uint16_t length, void *context)
{
    if(!context) return;
    Updater *u = context;

    if(status != SOCKET_STATUS_OK) {
        u->state = UPDATER_ERROR;
        return;
    }

    if(u->state == UPDATER_WAIT_FOR_FW_VERSION_RESPONSE) {
        if(parse_fw_version_info(data, length, &u->fw_version_info)) {
            //todo: check current fw version
        }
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
    [UPDATER_START_SEND_GET_FW_VERSION] = state_start_get_fw_version,
    [UPDATER_SENDING_GET_FW_VERSION] = state_wait,
    [UPDATER_WAIT_FOR_FW_VERSION_RESPONSE] = state_wait,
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
    updater->client->data_callback = on_data_received;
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

