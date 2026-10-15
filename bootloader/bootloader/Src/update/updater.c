#include "update/updater.h"
#include "flash.h"
#include "props.h"
#include "socket_client.h"
#include "secrets.h"
#include "stm32f4xx_hal.h"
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

static void state_verify_fw_version(Updater *u)
{
    if(u->fw_version_info.total_size > FLASH_STAGING_LEN && u->fw_version_info.total_size > FLASH_APP_LEN) {
        u->state = UPDATER_ERROR;
        return;
    } 

    Properties props;
    if(!get_props(&props)) {
        u->state = UPDATER_ERROR;
        return;
    }
    
    if(props.fw_version < u->fw_version_info.version) {
        u->state = UPDATER_START_SEND_GET_FW_CHUNK;
    } else {
        u->state = UPDATER_FINISHED;
    }
}

static void state_erase_staging(Updater *u)
{
    if(HAL_FLASH_Unlock() != HAL_OK) {
        u->state = UPDATER_ERROR;
        return;
    }

    FLASH_EraseInitTypeDef erase;
    erase.TypeErase = FLASH_TYPEERASE_SECTORS;
    erase.Sector = FLASH_SECTOR_6;
    erase.NbSectors = 2; //erase 6 and 7 sector
    erase.VoltageRange = FLASH_VOLTAGE_RANGE_3;

    uint32_t sector_error = 0;
    if(HAL_FLASHEx_Erase(&erase, &sector_error) != HAL_OK) {
        u->state = UPDATER_ERROR;
        HAL_FLASH_Lock();
        return;
    }
    HAL_FLASH_Lock();
    u->state = UPDATER_START_SEND_GET_FW_CHUNK;
}

static void on_get_fw_chunk_send(SocketStatus status, void *context)
{
    if(!context) return;
    Updater *u = context;

    if(status == SOCKET_STATUS_OK) {
        u->state = UPDATER_WAIT_FOR_FW_CHUNK;
    } else {
        u->state = UPDATER_ERROR;
    }
}

static void state_start_get_fw_chunk(Updater *u)
{
    uint32_t bytes_left = u->fw_version_info.total_size - u->fw_bytes_received;
    uint16_t chunk_size = bytes_left / 256;
    u->request_length = get_fw_chunk_request(u->fw_bytes_received, chunk_size, u->request_buffer, sizeof(u->request_buffer));
    if(u->request_length == 0) {
        u->state = UPDATER_ERROR;
        return;
    }

    SocketTaskStatus status = socket_send(u->client, u->request_buffer, u->request_length, on_get_fw_chunk_send);
    if(status == SOCKET_TASK_REJECTED) {
        u->state = UPDATER_ERROR;
    } else if(status == SOCKET_TASK_STARTED) {
        u->state = UPDATER_SENDING_GET_FW_CHUNK;
    }
}

static void state_save_chunk(Updater *u)
{
    if(HAL_FLASH_Unlock() != HAL_OK) {
        u->state = UPDATER_ERROR;
        return;
    }

    bool success = true;
    for(uint16_t i = 0; i < u->fw_chunk_length; i++) {
        uint32_t write_addr = FLASH_STAGING_ADDR + u->fw_bytes_received + i;
        if(HAL_FLASH_Program(FLASH_TYPEPROGRAM_BYTE, write_addr, u->fw_chunk[i]) != HAL_OK) {
            success = false;
            break;
        }
    }   

    if(success) {
        if(u->fw_bytes_received < u->fw_version_info.total_size) {
            u->state = UPDATER_START_SEND_GET_FW_CHUNK;
        } else {
            u->state = UPDATER_CPY_STAGING_TO_APP;
        }
    } else {
        u->state = UPDATER_ERROR;
    }

    HAL_FLASH_Lock();
}

static void state_cpy_staging_to_app(Updater *u)
{
    if(u->fw_bytes_received != u->fw_version_info.total_size) {
        u->state = UPDATER_ERROR;
        return;
    }

    if(HAL_FLASH_Unlock() != HAL_OK) {
        u->state = UPDATER_ERROR;
        return;
    }

    FLASH_EraseInitTypeDef erase;
    erase.TypeErase = FLASH_TYPEERASE_SECTORS;
    erase.Sector = FLASH_SECTOR_4;
    erase.NbSectors = 2; // erase 4 and 5 sectors - app sectors
    erase.VoltageRange = VOLTAGE_RANGE_3;

    uint32_t sector_error;
    if(HAL_FLASHEx_Erase(&erase, &sector_error) != HAL_OK) {
        u->state = UPDATER_ERROR;
        HAL_FLASH_Lock();
        return;
    }

    uint8_t *staging_bytes = (uint8_t *)FLASH_STAGING_ADDR;
    bool success = true;
    for(uint16_t i = 0; i < u->fw_bytes_received; i++) {
        if(HAL_FLASH_Program(FLASH_TYPEPROGRAM_BYTE, FLASH_APP_ADDR + i, staging_bytes[i]) != HAL_OK) {
            //todo: what to do now? Now my app is corrupted
            success = false;
            break;
        }
    }

    if(success) {
        u->state = UPDATER_UPDATE_METADATA;
    } else {
        u->state = UPDATER_ERROR;
    }
    HAL_FLASH_Lock();
}

static void state_update_metadata(Updater *u)
{
    Properties props;
    if(!get_props(&props)) {
        //todo: what now? I have app copied but cant update properties?
        u->state = UPDATER_ERROR;
        return;
    }

    props.fw_version = u->fw_version_info.version;
    props.fw_length = u->fw_version_info.total_size;

    if(!save_props(&props)) {
        u->state = UPDATER_ERROR;
        return;
    }

    u->state = UPDATER_START_DISCONNECTING;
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
        if(!parse_fw_version_info(data, length, &u->fw_version_info)) return;
        u->state = UPDATER_VERIFY_FW_VERSION;
    } else if(u->state == UPDATER_WAIT_FOR_FW_CHUNK) {
        if(!parse_fw_chunk(data, length, u->fw_chunk, &u->fw_chunk_length)) return;
        u->fw_bytes_received += u->fw_chunk_length;
        u->state = UPDATER_SAVE_CHUNK;
    }
}

static void on_connection_status_change(bool is_connected, void *context)
{
    if(!context) return;
    Updater *u = context;

    if(is_connected && u->state == UPDATER_CONNECTING) {
        u->state = UPDATER_START_SEND_GET_FW_VERSION;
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

    [UPDATER_VERIFY_FW_VERSION] = state_verify_fw_version,

    [UPDATER_ERASE_STAGING] = state_erase_staging,

    [UPDATER_START_SEND_GET_FW_CHUNK] = state_start_get_fw_chunk,
    [UPDATER_SENDING_GET_FW_CHUNK] = state_wait,
    [UPDATER_WAIT_FOR_FW_CHUNK] = state_wait,

    [UPDATER_SAVE_CHUNK] = state_save_chunk,
    [UPDATER_CPY_STAGING_TO_APP] = state_cpy_staging_to_app,
    [UPDATER_UPDATE_METADATA] = state_update_metadata,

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

