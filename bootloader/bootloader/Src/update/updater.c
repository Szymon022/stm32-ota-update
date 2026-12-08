#include "update/updater.h"
#include "crc.h"
#include "flash.h"
#include "props.h"
#include "socket_client.h"
#include "secrets.h"
#include "stm32f4xx_hal.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "uart.h"
#include "update/update_request.h"

#define UPDATER_MAX_COPY_RETRIES 3
#define UPDATER_MAX_VERIFY_RETRIES 3
#define UPDATER_MAX_REQUEST_WAIT_MS 10000
static char logger_buffer[1024];

static void updater_printf(Updater *u, char *str, ...)
{
    if(!u->logger) return;

    va_list ap;
    va_start(ap, str);

    uint16_t length = vsnprintf(logger_buffer, sizeof(logger_buffer), str, ap);
    if(length > sizeof(logger_buffer) - 1) {
        length = sizeof(logger_buffer) - 1;
    }
    uart_write(u->logger, (uint8_t *)logger_buffer, length);

    va_end(ap);
}

#define CASE_STR(x) case x: return #x

static const char *updater_state_to_str(UpdaterState state)
{
    switch (state) {
        CASE_STR(UPDATER_IDLE);

        CASE_STR(UPDATER_START_CONNECTING);
        CASE_STR(UPDATER_CONNECTING);

        CASE_STR(UPDATER_START_SEND_GET_FW_VERSION);
        CASE_STR(UPDATER_SENDING_GET_FW_VERSION);
        CASE_STR(UPDATER_WAIT_FOR_FW_VERSION_RESPONSE);

        CASE_STR(UPDATER_VERIFY_FW_VERSION);

        CASE_STR(UPDATER_ERASE_STAGING);

        CASE_STR(UPDATER_START_SEND_GET_FW_CHUNK);
        CASE_STR(UPDATER_SENDING_GET_FW_CHUNK);
        CASE_STR(UPDATER_WAIT_FOR_FW_CHUNK);

        CASE_STR(UPDATER_SAVE_CHUNK);
        CASE_STR(UPDATER_VERIFY_STAGING);
        CASE_STR(UPDATER_CPY_STAGING_TO_APP);
        CASE_STR(UPDATER_VERIFY_APP);
        CASE_STR(UPDATER_UPDATE_METADATA);

        CASE_STR(UPDATER_START_DISCONNECTING);
        CASE_STR(UPDATER_DISCONNECTING);

        CASE_STR(UPDATER_FINISHED);
        CASE_STR(UPDATER_ERROR);

        case __updater_state_count:
        default:
            return "UPDATER_UNKNOWN";
    }
}

static const char *updater_error_to_str(UpdaterError error)
{
    switch(error) {
        CASE_STR(UPDATER_ERROR_NONE);
        CASE_STR(UPDATER_ERROR_NETWORK);
        CASE_STR(UPDATER_ERROR_LOGIC);
        CASE_STR(UPDATER_ERROR_IMAGE_TOO_LARGE);
        CASE_STR(UPDATER_ERROR_IMAGE_0_SIZE);
        CASE_STR(UPDATER_ERROR_IMAGE_CORRUPTED);
        CASE_STR(UPDATER_ERROR_APP_SECTOR_CORRUPTED);
        CASE_STR(UPDATER_ERROR_FLASH);
        CASE_STR(UPDATER_ERROR_RESPONSE_TIMEOUT);
        default:
            return "UPDATER_UNKNOWN";
    }
}

static void updater_abort(Updater *u, UpdaterError error)
{
    updater_printf(u, "[UPDATER]: updater_abort() on error=%s. current_state=%s, is_connected=%s\r\n", 
            updater_error_to_str(error), 
            updater_state_to_str(u->state), 
            socket_is_connected(u->client) ? "true" : "false");
    HAL_FLASH_Lock();
    u->error = error;

    if(socket_is_connected(u->client)) {
        u->state = UPDATER_START_DISCONNECTING;
    } else {
        u->state = UPDATER_ERROR;
    }
}

static void state_wait(Updater *u)
{
    (void)u;
}

static void state_wait_response(Updater *u)
{
    if(HAL_GetTick() - u->request_send_timestamp > UPDATER_MAX_REQUEST_WAIT_MS) {
        updater_abort(u, UPDATER_ERROR_RESPONSE_TIMEOUT);
    }
}

static void state_start_connecting(Updater *u)
{
    SocketTaskStatus status = socket_connect(u->client, OTA_SERVER_IP, OTA_SERVER_PORT, true);
    if(status == SOCKET_TASK_REJECTED) {
        updater_printf(u, "[UPDATER]: socket_connect task rejected\r\n");
        updater_abort(u, UPDATER_ERROR_LOGIC);
    } else if(status == SOCKET_TASK_STARTED) {
        updater_printf(u, "[UPDATER]: socket_connect task started\r\n");
        u->state = UPDATER_CONNECTING;
    }
}

static void on_get_fw_version_send(SocketStatus status, void *context)
{
    if(!context) return;
    Updater *u = context;

    if(u->state != UPDATER_SENDING_GET_FW_VERSION) return;

    if(status == SOCKET_STATUS_OK) {
        u->state = UPDATER_WAIT_FOR_FW_VERSION_RESPONSE;
    } else {
        if(u->retries >= UPDATER_MAX_NET_RETRIES) {
            updater_printf(u, "[UPDATER]: exceeded UPDATER_MAX_NET_RETRIES. Aborting update.\r\n");
            updater_abort(u, UPDATER_ERROR_NETWORK);
            return;
        }        

        u->retries++;
        u->state = UPDATER_START_SEND_GET_FW_VERSION;
    }
}

static void state_start_get_fw_version(Updater *u)
{
    u->request_length = get_version_request(u->request_buffer, sizeof(u->request_buffer));
    if(u->request_length == 0) {
        updater_abort(u, UPDATER_ERROR_LOGIC);
        return;
    }
    SocketTaskStatus status = socket_send(u->client, u->request_buffer, u->request_length, on_get_fw_version_send);
    if(status == SOCKET_TASK_REJECTED) {
        updater_abort(u, UPDATER_ERROR_LOGIC);
    } else if(status == SOCKET_TASK_STARTED) {
        u->state = UPDATER_SENDING_GET_FW_VERSION;
        u->request_send_timestamp = HAL_GetTick();
    }
}

static void state_verify_fw_version(Updater *u)
{
    if(u->fw_version_info.total_size == 0) {
        updater_printf(u, "[UPDATER]: Received total_size == 0. Aborting update.\r\n");
        updater_abort(u, UPDATER_ERROR_IMAGE_0_SIZE);
        return;
    }

    if(u->fw_version_info.total_size > FLASH_STAGING_LEN || u->fw_version_info.total_size > FLASH_APP0_LEN) {
        updater_printf(u, "[UPDATER]: Firmware image too large (FLASH_STAGING_LEN=%d, FLASH_APP_LEN=%d. Received=%d). Aborting update.\r\n",
                FLASH_STAGING_LEN, FLASH_APP0_LEN, u->fw_version_info.total_size);
        updater_abort(u, UPDATER_ERROR_IMAGE_TOO_LARGE);
        return;
    } 

    Properties props;
    if(!get_props(&props)) {
        updater_printf(u, "[UPDATER]: Failed to read props. Aborting update.\r\n");
        updater_abort(u, UPDATER_ERROR_FLASH);
        return;
    }

    FwVersionInfo *info = &u->fw_version_info;

    u->download_bank = 1 - props.active_bank;
    uint32_t max_bank_length = u->download_bank == 0 ? FLASH_APP0_LEN : FLASH_APP1_LEN;

    if(info->total_size > max_bank_length) {
        updater_printf(u, "[UPDATER]: Firmware image too large (APP_BANK_%d=%d bytes, Received=%d bytes). Aborting update.\r\n",
                u->download_bank, max_bank_length, info->total_size);
        updater_abort(u, UPDATER_ERROR_IMAGE_TOO_LARGE);
        return;
    }
    
    BankInfo *current_bank = &props.banks[props.active_bank];
    uint32_t current_version = current_bank->version;

    if(current_bank->state != BANK_CONFIRMED || current_version < info->version) {
        updater_printf(u, "[UPDATER]: Needs update. Local version=%d. Server version=%d. Erasing staging\r\n", current_version, info->version);
        u->state = UPDATER_ERASE_STAGING;
    } else {
        updater_printf(u, "[UPDATER]: Update not needed: Local version=%d. Server version=%d. [bank_state=%d]. Aborting update\r\n", current_version, info->version, current_bank->state);
        u->state = UPDATER_START_DISCONNECTING;
    }
}

static void state_erase_staging(Updater *u)
{
    if(HAL_FLASH_Unlock() != HAL_OK) {
        updater_printf(u, "[UPDATER]: Failed to unlock flash\r\n");
        updater_abort(u, UPDATER_ERROR_FLASH);
        return;
    }

    FLASH_EraseInitTypeDef erase;
    erase.TypeErase = FLASH_TYPEERASE_SECTORS;
    erase.Sector = FLASH_SECTOR_6;
    erase.NbSectors = 2; //erase 6 and 7 sector
    erase.VoltageRange = FLASH_VOLTAGE_RANGE_3;

    uint32_t sector_error = 0;
    if(HAL_FLASHEx_Erase(&erase, &sector_error) != HAL_OK) {
        updater_printf(u, "[UPDATER]: Failed to erase staging\r\n");
        updater_abort(u, UPDATER_ERROR_FLASH);
        return;
    }
    HAL_FLASH_Lock();
    updater_printf(u, "[UPDATER]: Erased staging\r\n");
    u->state = UPDATER_START_SEND_GET_FW_CHUNK;
}

static void on_get_fw_chunk_send(SocketStatus status, void *context)
{
    if(!context) return;
    Updater *u = context;

    if(u->state != UPDATER_SENDING_GET_FW_CHUNK) return;

    if(status == SOCKET_STATUS_OK) {
        updater_printf(u, "[UPDATER]: send get_fw_chunk_request\r\n");
        u->state = UPDATER_WAIT_FOR_FW_CHUNK;
    } else {
        if(u->retries >= UPDATER_MAX_NET_RETRIES) {
            updater_printf(u, "[UPDATER]: Exceeded UPDATER_MAX_NET_RETRIES in on_get_fw_chunk_send. Aborting update.\r\n");
            updater_abort(u, UPDATER_ERROR_NETWORK);
            return;
        }
        u->retries += 1;
        u->state = UPDATER_START_SEND_GET_FW_CHUNK;
    }
}

static void state_start_get_fw_chunk(Updater *u)
{
    uint32_t bytes_left = u->fw_version_info.total_size - u->fw_bytes_received;
    uint16_t chunk_size = (bytes_left > sizeof(u->fw_chunk)) ? sizeof(u->fw_chunk) : bytes_left;
    u->request_length = get_fw_chunk_request(u->fw_bytes_received, chunk_size, u->request_buffer, sizeof(u->request_buffer));
    if(u->request_length == 0) {
        updater_abort(u, UPDATER_ERROR_LOGIC);
        return;
    }

    SocketTaskStatus status = socket_send(u->client, u->request_buffer, u->request_length, on_get_fw_chunk_send);
    if(status == SOCKET_TASK_REJECTED) {
        updater_abort(u, UPDATER_ERROR_LOGIC);
    } else if(status == SOCKET_TASK_STARTED) {
        u->state = UPDATER_SENDING_GET_FW_CHUNK;
        u->request_send_timestamp = HAL_GetTick();
    }
}

static void state_save_chunk(Updater *u)
{
    if(HAL_FLASH_Unlock() != HAL_OK) {
        updater_printf(u, "[UPDATER]: Failed to unlock flash\r\n");
        updater_abort(u, UPDATER_ERROR_FLASH);
        return;
    }

    bool is_chunk_saved = flash_write(FLASH_STAGING_ADDR + u->fw_bytes_received, u->fw_chunk, u->fw_chunk_length);

    if(is_chunk_saved) {
        u->fw_bytes_received += u->fw_chunk_length;
        if(u->fw_bytes_received < u->fw_version_info.total_size) {
            u->state = UPDATER_START_SEND_GET_FW_CHUNK;
        } else {
            u->state = UPDATER_VERIFY_STAGING;
        }
    } else {
        updater_printf(u, "[UPDATER]: Failed to save chunk. Aborting update.\r\n");
        updater_abort(u, UPDATER_ERROR_FLASH);
        return;
    }

    HAL_FLASH_Lock();
}

static void state_verify_staging(Updater *u)
{
    uint32_t expected_crc = u->fw_version_info.crc32;

    uint8_t *staging = (uint8_t *)FLASH_STAGING_ADDR;
    uint32_t staging_crc = crc32_calc(staging, u->fw_version_info.total_size);
    if(staging_crc == expected_crc) {
        u->verify_retries = 0;
        u->state = UPDATER_CPY_STAGING_TO_APP;
        return;
    } 

    if(u->verify_retries < UPDATER_MAX_VERIFY_RETRIES && socket_is_connected(u->client)) {
        updater_printf(u, "[UPDATER]: Expected staging crc=%08lX, actual=%08lX\r\n", expected_crc, staging_crc);
        u->verify_retries++;
        u->fw_bytes_received = 0;
        u->fw_chunk_length = 0;
        u->state = UPDATER_ERASE_STAGING;
    } else {
        updater_printf(u, "[UPDATER]: Staging crc check failed. Exceeded verify retries.\r\n");
        updater_abort(u, UPDATER_ERROR_IMAGE_CORRUPTED);
    }
}

static void state_cpy_staging_to_app(Updater *u)
{
    if(u->fw_bytes_received != u->fw_version_info.total_size) {
        updater_printf(u, "[UPDATER]: Received != expected fw size\r\n");
        updater_abort(u, UPDATER_ERROR_LOGIC);
        return;
    }

    Properties props;
    if(!get_props(&props)) {
        updater_printf(u, "[UPDATER]: Failed to get props.\r\n");
        updater_abort(u, UPDATER_ERROR_FLASH);
        return;
    }

    if(props.banks[0].state == BANK_CONFIRMED) {
        props.banks[0].state = BANK_PENDING;
        if(!save_props(&props)) {
            updater_printf(u, "[UPDATER]: Failed to invalidate app.\r\n");
            updater_abort(u, UPDATER_ERROR_FLASH);
            return;
        }
    }

    if(HAL_FLASH_Unlock() != HAL_OK) {
        updater_printf(u, "[UPDATER]: Failed to unlock flash. Aborting update.\r\n");
        updater_abort(u, UPDATER_ERROR_FLASH);
        return;
    }

    FLASH_EraseInitTypeDef erase;
    erase.TypeErase = FLASH_TYPEERASE_SECTORS;
    erase.Sector = FLASH_SECTOR_4;
    erase.NbSectors = 2; // erase 4 and 5 sectors - app sectors
    erase.VoltageRange = FLASH_VOLTAGE_RANGE_3;

    uint32_t sector_error;
    if(HAL_FLASHEx_Erase(&erase, &sector_error) != HAL_OK) {
        updater_printf(u, "[UPDATER]: Failed to erase app sector. Aborting update.\r\n");
        updater_abort(u, UPDATER_ERROR_APP_SECTOR_CORRUPTED);
        return;
    }

    uint8_t *staging_bytes = (uint8_t *)FLASH_STAGING_ADDR;
    bool success = flash_write(FLASH_APP0_ADDR, staging_bytes, u->fw_bytes_received);

    if(success) {
        updater_printf(u, "[UPDATER]: Copied staging to app.\r\n");
        u->state = UPDATER_VERIFY_APP;
    } else {
        updater_printf(u, "[UPDATER]: Failed to copy stg to app. Aborting update.\r\n");
        updater_abort(u, UPDATER_ERROR_APP_SECTOR_CORRUPTED);
        return;
    }
    HAL_FLASH_Lock();
}

static void state_verify_app(Updater *u)
{
    uint32_t app_crc = crc32_calc((uint8_t *)FLASH_APP0_ADDR, u->fw_version_info.total_size);
    if(app_crc == u->fw_version_info.crc32) {
        updater_printf(u, "[UPDATER]: App crc verified.\r\n");
        u->copy_retries = 0;
        u->state = UPDATER_UPDATE_METADATA;
        return;
    }

    updater_printf(u, "[UPDATER]: App crc mismatch: expected=%08lX got=%08lX (attempt %d)\r\n",
                   (unsigned long)u->fw_version_info.crc32, (unsigned long)app_crc, u->copy_retries + 1);

    if(u->copy_retries < UPDATER_MAX_COPY_RETRIES) {
        u->copy_retries++;
        u->state = UPDATER_CPY_STAGING_TO_APP;
    } else {
        updater_printf(u, "[UPDATER]: App crc check failed. Exceeded verify retries.\r\n");
        updater_abort(u, UPDATER_ERROR_APP_SECTOR_CORRUPTED);
    }
}
static void state_update_metadata(Updater *u)
{
    Properties props;
    if(!get_props(&props)) {
        updater_printf(u, "[UPDATER]: Failed to get props. Aborting update.\r\n");
        updater_abort(u, UPDATER_ERROR_FLASH);
        return;
    }

    FwVersionInfo *info = &u->fw_version_info;

    BankInfo *bank = &props.banks[0];
    bank->version = info->version;
    bank->length = info->total_size;
    bank->crc32 = info->crc32;
    bank->state = BANK_CONFIRMED;

    if(!save_props(&props)) {
        updater_printf(u, "[UPDATER]: Failed to save props. Aborting update.\r\n");
        updater_abort(u, UPDATER_ERROR_FLASH);
        return;
    }
    updater_printf(u, "[UPDATER]: Saved props fw_version=%d, fw_length=%d, fw_crc=%08lX, bank_state=%d\r\n", 
            bank->version, bank->length, bank->crc32, bank->state);

    u->state = UPDATER_START_DISCONNECTING;
}

static void state_start_disconnecting(Updater *u)
{
    if(!socket_is_connected(u->client)) {
        u->state = (u->error == UPDATER_ERROR_NONE) ? UPDATER_FINISHED : UPDATER_ERROR; 
        updater_printf(u, "[UPDATER]: Update finished. is_success=%s\r\n", u->state == UPDATER_FINISHED ? "true" : "false");
        return;
    }

    SocketTaskStatus status = socket_disconnect(u->client);
    if(status == SOCKET_TASK_REJECTED) {
        if(u->error == UPDATER_ERROR_NONE) {
            u->error = UPDATER_ERROR_LOGIC;
        }
        u->state = UPDATER_ERROR;
        updater_printf(u, "[UPDATER]: Disconnect task rejected. is_success=%s\r\n", u->state == UPDATER_FINISHED ? "true" : "false");
    } else if(status == SOCKET_TASK_STARTED) {
        updater_printf(u, "[UPDATER]: started disconnecting\r\n");
        u->state = UPDATER_DISCONNECTING;
    }
}

static void on_data_received(SocketStatus status, uint8_t *data, uint16_t length, void *context)
{
    if(!context) return;
    Updater *u = context;

    if(status != SOCKET_STATUS_OK && u->retries >= UPDATER_MAX_NET_RETRIES) {
        updater_printf(u, "[UPDATER]: exceeded UPDATER_MAX_NET_RETRIES in on_data_received. Aborting update.\r\n");
        updater_abort(u, UPDATER_ERROR_NETWORK);
        return;
    }

    if(u->state == UPDATER_WAIT_FOR_FW_VERSION_RESPONSE) {
        if(status != SOCKET_STATUS_OK) {
            u->retries += 1;
            u->state = UPDATER_START_SEND_GET_FW_VERSION;
            return;
        }
        if(!parse_fw_version_info(data, length, &u->fw_version_info)) {
            updater_printf(u, "[UPDATER]: Failed to parse fw_version_info response. Aborting update.\r\n");
            updater_abort(u, UPDATER_ERROR_NETWORK);
            return;
        }
        updater_printf(u, "[UPDATER]: Received fw_version_info\r\n");
        u->retries = 0;
        u->state = UPDATER_VERIFY_FW_VERSION;
    } else if(u->state == UPDATER_WAIT_FOR_FW_CHUNK) {
        if(status != SOCKET_STATUS_OK) {
            u->retries += 1;
            u->state = UPDATER_START_SEND_GET_FW_CHUNK;
            return;
        }
        if(!parse_fw_chunk(data, length, sizeof(u->fw_chunk), u->fw_chunk, &u->fw_chunk_length)) {
            updater_printf(u, "[UPDATER]: Failed to parse fw_chunk response. Aborting update.\r\n");
            updater_abort(u, UPDATER_ERROR_NETWORK);
            return;
        }
        if(u->fw_chunk_length == 0 || u->fw_bytes_received + u->fw_chunk_length > u->fw_version_info.total_size) {
            if(u->fw_chunk_length == 0) {
                updater_printf(u, "[UPDATER]: Chunk length was 0. Aborting update.\r\n");
            } else if(u->fw_bytes_received + u->fw_chunk_length > u->fw_version_info.total_size) {
                updater_printf(u, "[UPDATER]: Received more bytes than we expected. Aborting update.\r\n");
            }
            updater_abort(u, UPDATER_ERROR_NETWORK);
            return;
        }
        uint32_t received = u->fw_bytes_received + u->fw_chunk_length;
        uint8_t received_percent = (received / (float)u->fw_version_info.total_size ) * 100;
        updater_printf(u, "[UPDATER]: Received %d/%d bytes [%d%%].\r\n", received, u->fw_version_info.total_size, received_percent);
        u->retries = 0;
        u->state = UPDATER_SAVE_CHUNK;
    } else {
        updater_printf(u, "[UPDATER]: Received unknown response type. Aborting update.\r\n");
        updater_abort(u, UPDATER_ERROR_NETWORK);
    }
}

static bool download_complete_state(const Updater *u)
{
    switch (u->state) {
        case UPDATER_VERIFY_STAGING:
        case UPDATER_CPY_STAGING_TO_APP:
        case UPDATER_VERIFY_APP:
        case UPDATER_UPDATE_METADATA:
            return true;
        case UPDATER_SAVE_CHUNK:
            return u->fw_bytes_received + u->fw_chunk_length == u->fw_version_info.total_size;
        default:
            return false;
    }
}

static void on_connection_status_change(bool is_connected, void *context)
{
    if(!context) return;
    Updater *u = context;

    if(is_connected && u->state == UPDATER_CONNECTING) {
        updater_printf(u, "[UPDATER]: connected to ota server\r\n");
        u->state = UPDATER_START_SEND_GET_FW_VERSION;
    } else if(!is_connected) {
        if(u->state == UPDATER_START_DISCONNECTING || u->state == UPDATER_DISCONNECTING) {
            u->state = (u->error == UPDATER_ERROR_NONE) ? UPDATER_FINISHED : UPDATER_ERROR;
            updater_printf(u, "[UPDATER]: Disconnected, but update finished. is_success=%s\r\n", u->state == UPDATER_FINISHED ? "true" : "false");
        } else if(download_complete_state(u)) {
            updater_printf(u, "[UPDATER]: Disconnected, but all bytes received. Continuing.\r\n");
        } else if(u->state != UPDATER_IDLE && u->state != UPDATER_ERROR && u->state != UPDATER_FINISHED) {
            updater_printf(u, "[UPDATER]: Not all bytes received. Aborting update.\r\n");
            updater_abort(u, UPDATER_ERROR_NETWORK);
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
    [UPDATER_WAIT_FOR_FW_VERSION_RESPONSE] = state_wait_response,

    [UPDATER_VERIFY_FW_VERSION] = state_verify_fw_version,

    [UPDATER_ERASE_STAGING] = state_erase_staging,

    [UPDATER_START_SEND_GET_FW_CHUNK] = state_start_get_fw_chunk,
    [UPDATER_SENDING_GET_FW_CHUNK] = state_wait,
    [UPDATER_WAIT_FOR_FW_CHUNK] = state_wait_response,

    [UPDATER_SAVE_CHUNK] = state_save_chunk,
    [UPDATER_VERIFY_STAGING] = state_verify_staging,
    [UPDATER_CPY_STAGING_TO_APP] = state_cpy_staging_to_app,
    [UPDATER_VERIFY_APP] = state_verify_app,
    [UPDATER_UPDATE_METADATA] = state_update_metadata,

    [UPDATER_START_DISCONNECTING] = state_start_disconnecting,
    [UPDATER_DISCONNECTING] = state_wait,
    [UPDATER_FINISHED] = state_wait,
    [UPDATER_ERROR] = state_wait
};

bool updater_init(Updater *updater, SocketClient *client, Uart *logger)
{
    if(!updater || !client) return false;

    memset(updater, 0, sizeof(Updater));

    updater->logger = logger;
    updater->client = client;
    updater->client->context = updater;
    updater->client->data_callback = on_data_received;
    updater->client->connection_callback = on_connection_status_change;
    updater->state = UPDATER_IDLE;
    updater->error = UPDATER_ERROR_NONE;

    return true;
}

void updater_tick(Updater *u)
{
    if(!u || u->state >= __updater_state_count) return;
    handlers[u->state](u);
    socket_tick(u->client);
}

void updater_start_update(Updater *u)
{
    if(!u) return;
    if(u->state != UPDATER_IDLE && u->state != UPDATER_ERROR && u->state != UPDATER_FINISHED) return;

    u->error = UPDATER_ERROR_NONE;
    u->state = UPDATER_START_CONNECTING;
    u->fw_bytes_received = 0;
    u->fw_chunk_length = 0;
    u->retries = 0;
    u->copy_retries = 0;
    u->verify_retries = 0;
}

