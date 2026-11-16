#include <string.h>
#include <stdbool.h>
#include "fff.h"
#include "unity.h"
#include "update/updater.h"
#include "update/update_request.h"
#include "socket_client.h"
#include "crc.h"
#include "flash/flash.h"
#include "flash/props.h"
#include "secrets.h"
#include "uart.h"
#include "stm32f4xx_hal.h"

DEFINE_FFF_GLOBALS

typedef void (*SendCallback)(SocketStatus status, void *context);

FAKE_VALUE_FUNC(uint32_t, HAL_GetTick);
FAKE_VALUE_FUNC(HAL_StatusTypeDef, HAL_FLASH_Unlock);
FAKE_VALUE_FUNC(HAL_StatusTypeDef, HAL_FLASH_Lock);
FAKE_VALUE_FUNC(HAL_StatusTypeDef, HAL_FLASHEx_Erase, FLASH_EraseInitTypeDef *, uint32_t *);

FAKE_VALUE_FUNC(uint16_t, uart_write, Uart *, const uint8_t *, const uint16_t);

FAKE_VALUE_FUNC(bool, socket_is_connected, const SocketClient *);                              // GUESS: maybe const SocketClient *
FAKE_VALUE_FUNC(SocketTaskStatus, socket_connect, SocketClient *, const char *, const char *); // GUESS: ip/port types
FAKE_VALUE_FUNC(SocketTaskStatus, socket_send, SocketClient *, uint8_t *, uint16_t, SendCallback);
FAKE_VALUE_FUNC(SocketTaskStatus, socket_disconnect, SocketClient *);
FAKE_VOID_FUNC(socket_tick, SocketClient *);

FAKE_VALUE_FUNC(uint8_t, get_version_request, uint8_t *, uint16_t);
FAKE_VALUE_FUNC(uint8_t, get_fw_chunk_request, uint32_t, uint16_t, uint8_t *, uint16_t);
FAKE_VALUE_FUNC(bool, parse_fw_version_info, uint8_t *, uint16_t, FwVersionInfo *);
FAKE_VALUE_FUNC(bool, parse_fw_chunk, uint8_t *, uint16_t, uint16_t, uint8_t *, uint16_t *);

FAKE_VALUE_FUNC(uint32_t, crc32_calc, const uint8_t *, uint32_t);
FAKE_VALUE_FUNC(bool, flash_write, uint32_t, const uint8_t *, uint32_t);
FAKE_VALUE_FUNC(bool, get_props, Properties *);
FAKE_VALUE_FUNC(bool, save_props, Properties *);

static Updater updater;
static SocketClient client;
static Uart logger;

void setUp(void)
{
    memset(&updater, 0, sizeof(updater));
    memset(&client, 0, sizeof(client));
    memset(&logger, 0, sizeof(logger));
}

void tearDown(void)
{
    RESET_FAKE(HAL_GetTick);
    RESET_FAKE(HAL_FLASH_Unlock);
    RESET_FAKE(HAL_FLASH_Lock);
    RESET_FAKE(HAL_FLASHEx_Erase);

    RESET_FAKE(uart_write);

    RESET_FAKE(socket_is_connected);
    RESET_FAKE(socket_connect);
    RESET_FAKE(socket_send);
    RESET_FAKE(socket_disconnect);
    RESET_FAKE(socket_tick);

    RESET_FAKE(get_version_request);
    RESET_FAKE(get_fw_chunk_request);
    RESET_FAKE(parse_fw_version_info);
    RESET_FAKE(parse_fw_chunk);

    RESET_FAKE(crc32_calc);
    RESET_FAKE(flash_write);
    RESET_FAKE(get_props);
    RESET_FAKE(save_props);
}

void GIVEN_NULL_pointers_WHEN_updater_init_called_THEN_returns_false(void)
{
    TEST_ASSERT_FALSE(updater_init(NULL, &client, &logger));
    TEST_ASSERT_FALSE(updater_init(&updater, NULL, &logger));
}

void GIVEN_valid_arguments_WHEN_updater_init_called_THEN_returns_true_AND_fields_are_initialized(void)
{
    updater.retries = 7;

    TEST_ASSERT_TRUE(updater_init(&updater, &client, &logger));

    TEST_ASSERT_EQUAL(UPDATER_IDLE, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
    TEST_ASSERT_EQUAL(0, updater.retries);
    TEST_ASSERT_EQUAL_PTR(&client, updater.client);
    TEST_ASSERT_EQUAL_PTR(&logger, updater.logger);

    TEST_ASSERT_EQUAL_PTR(&updater, client.context);
    TEST_ASSERT_NOT_NULL(client.data_callback);
    TEST_ASSERT_NOT_NULL(client.connection_callback);
}

static void init_updater(UpdaterState state)
{
    TEST_ASSERT_TRUE(updater_init(&updater, &client, &logger));
    updater.state = state;
}

void GIVEN_UPDATER_START_CONNECTING_state_WHEN_updater_tick_called_AND_task_started_THEN_transitions_to_CONNECTING(void)
{
    init_updater(UPDATER_START_CONNECTING);
    socket_connect_fake.return_val = SOCKET_TASK_STARTED;

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_CONNECTING, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);

    TEST_ASSERT_EQUAL(1, socket_connect_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(&client, socket_connect_fake.arg0_val);
    TEST_ASSERT_EQUAL_STRING(OTA_SERVER_IP, socket_connect_fake.arg1_val);
    TEST_ASSERT_EQUAL_STRING(OTA_SERVER_PORT, socket_connect_fake.arg2_val);

    TEST_ASSERT_EQUAL(1, socket_tick_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(&client, socket_tick_fake.arg0_val);
}

void GIVEN_UPDATER_START_CONNECTING_state_WHEN_updater_tick_called_AND_task_busy_THEN_state_stays_the_same(void)
{
    init_updater(UPDATER_START_CONNECTING);
    socket_connect_fake.return_val = SOCKET_TASK_BUSY;

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_START_CONNECTING, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
    TEST_ASSERT_EQUAL(1, socket_connect_fake.call_count);
    TEST_ASSERT_EQUAL(1, socket_tick_fake.call_count);
}

void GIVEN_UPDATER_START_CONNECTING_state_WHEN_updater_tick_called_AND_task_rejected_AND_not_connected_THEN_aborts_to_ERROR_with_LOGIC(void)
{
    init_updater(UPDATER_START_CONNECTING);
    socket_connect_fake.return_val = SOCKET_TASK_REJECTED;
    socket_is_connected_fake.return_val = false;

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_ERROR, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_LOGIC, updater.error);
    TEST_ASSERT_EQUAL(1, HAL_FLASH_Lock_fake.call_count); // abort always locks flash
    TEST_ASSERT_EQUAL(0, socket_disconnect_fake.call_count);
    TEST_ASSERT_EQUAL(1, socket_tick_fake.call_count);
}

void GIVEN_UPDATER_START_CONNECTING_state_WHEN_updater_tick_called_AND_task_rejected_AND_connected_THEN_aborts_to_START_DISCONNECTING(void)
{
    init_updater(UPDATER_START_CONNECTING);
    socket_connect_fake.return_val = SOCKET_TASK_REJECTED;
    socket_is_connected_fake.return_val = true;

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_START_DISCONNECTING, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_LOGIC, updater.error);
    TEST_ASSERT_EQUAL(1, HAL_FLASH_Lock_fake.call_count);
}

void GIVEN_UPDATER_START_CONNECTING_state_WHEN_task_rejected_THEN_logs_to_logger(void)
{
    init_updater(UPDATER_START_CONNECTING);
    socket_connect_fake.return_val = SOCKET_TASK_REJECTED;

    updater_tick(&updater);

    TEST_ASSERT_GREATER_THAN(0, uart_write_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(&logger, uart_write_fake.arg0_val);
}

void GIVEN_NULL_logger_WHEN_task_rejected_THEN_nothing_written_AND_no_crash(void)
{
    TEST_ASSERT_TRUE(updater_init(&updater, &client, NULL));
    updater.state = UPDATER_START_CONNECTING;
    socket_connect_fake.return_val = SOCKET_TASK_REJECTED;

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_ERROR, updater.state);
    TEST_ASSERT_EQUAL(0, uart_write_fake.call_count);
}

void GIVEN_NULL_pointer_WHEN_updater_start_update_called_THEN_returns_safely(void)
{
    updater_start_update(NULL);
    TEST_ASSERT_EQUAL(0, socket_connect_fake.call_count);
}

void GIVEN_startable_state_WHEN_updater_start_update_called_THEN_state_set_AND_counters_cleared(void)
{
    UpdaterState startable[] = { UPDATER_IDLE, UPDATER_ERROR, UPDATER_FINISHED };

    for(uint8_t i = 0; i < sizeof(startable) / sizeof(startable[0]); i++) {
        init_updater(startable[i]);

        updater.error = UPDATER_ERROR_NETWORK;
        updater.fw_bytes_received = 4096;
        updater.fw_chunk_length = 512;
        updater.retries = 2;
        updater.copy_retries = 3;
        updater.verify_retries = 1;

        updater_start_update(&updater);

        TEST_ASSERT_EQUAL(UPDATER_START_CONNECTING, updater.state);
        TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
        TEST_ASSERT_EQUAL(0, updater.fw_bytes_received);
        TEST_ASSERT_EQUAL(0, updater.fw_chunk_length);
        TEST_ASSERT_EQUAL(0, updater.retries);
        TEST_ASSERT_EQUAL(0, updater.copy_retries);
        TEST_ASSERT_EQUAL(0, updater.verify_retries);
    }
}

void GIVEN_update_in_progress_WHEN_updater_start_update_called_THEN_ignored(void)
{
    UpdaterState busy[] = {
        UPDATER_START_CONNECTING, UPDATER_CONNECTING,
        UPDATER_START_SEND_GET_FW_VERSION, UPDATER_WAIT_FOR_FW_CHUNK,
        UPDATER_SAVE_CHUNK, UPDATER_CPY_STAGING_TO_APP,
        UPDATER_START_DISCONNECTING, UPDATER_DISCONNECTING
    };

    for(uint8_t i = 0; i < sizeof(busy) / sizeof(busy[0]); i++) {
        init_updater(busy[i]);
        updater.retries = 2;
        updater.fw_bytes_received = 100;

        updater_start_update(&updater);

        TEST_ASSERT_EQUAL(busy[i], updater.state);
        TEST_ASSERT_EQUAL(2, updater.retries);
        TEST_ASSERT_EQUAL(100, updater.fw_bytes_received);
    }
}

void GIVEN_NULL_pointer_WHEN_updater_tick_called_THEN_returns_safely(void)
{
    updater_tick(NULL);
    TEST_ASSERT_EQUAL(0, socket_tick_fake.call_count);
}

void GIVEN_out_of_range_state_WHEN_updater_tick_called_THEN_nothing_happens(void)
{
    init_updater((UpdaterState)__updater_state_count);

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(__updater_state_count, updater.state);
    TEST_ASSERT_EQUAL(0, socket_tick_fake.call_count);
    TEST_ASSERT_EQUAL(0, socket_connect_fake.call_count);
}

void GIVEN_waiting_states_WHEN_updater_tick_called_THEN_only_socket_ticked_AND_state_unchanged(void)
{
    UpdaterState waiting[] = {
        UPDATER_IDLE, UPDATER_CONNECTING, UPDATER_SENDING_GET_FW_VERSION,
        UPDATER_SENDING_GET_FW_CHUNK, UPDATER_DISCONNECTING,
        UPDATER_FINISHED, UPDATER_ERROR
    };

    for(uint8_t i = 0; i < sizeof(waiting) / sizeof(waiting[0]); i++) {
        RESET_FAKE(socket_tick);
        init_updater(waiting[i]);

        updater_tick(&updater);

        TEST_ASSERT_EQUAL(waiting[i], updater.state);
        TEST_ASSERT_EQUAL(1, socket_tick_fake.call_count);
        TEST_ASSERT_EQUAL_PTR(&client, socket_tick_fake.arg0_val);
    }
    TEST_ASSERT_EQUAL(0, socket_connect_fake.call_count);
    TEST_ASSERT_EQUAL(0, socket_send_fake.call_count);
}

void GIVEN_any_non_startable_state_WHEN_updater_start_update_called_THEN_ignored(void)
{
    for(UpdaterState s = UPDATER_IDLE; s < __updater_state_count; s++) {
        if(s == UPDATER_IDLE || s == UPDATER_ERROR || s == UPDATER_FINISHED) continue;

        init_updater(s);
        updater.error = UPDATER_ERROR_NETWORK;
        updater.retries = 2;

        updater_start_update(&updater);

        TEST_ASSERT_EQUAL(s, updater.state);
        TEST_ASSERT_EQUAL(UPDATER_ERROR_NETWORK, updater.error);
        TEST_ASSERT_EQUAL(2, updater.retries);
    }
}

void GIVEN_state_far_beyond_range_WHEN_updater_tick_called_THEN_nothing_happens(void)
{
    init_updater((UpdaterState)200);

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(200, updater.state);
    TEST_ASSERT_EQUAL(0, socket_tick_fake.call_count);
}

void GIVEN_UPDATER_START_CONNECTING_state_WHEN_task_started_or_busy_THEN_flash_not_locked_AND_no_error(void)
{
    SocketTaskStatus results[] = { SOCKET_TASK_STARTED, SOCKET_TASK_BUSY };

    for(uint8_t i = 0; i < sizeof(results) / sizeof(results[0]); i++) {
        RESET_FAKE(HAL_FLASH_Lock);
        init_updater(UPDATER_START_CONNECTING);
        socket_connect_fake.return_val = results[i];

        updater_tick(&updater);

        TEST_ASSERT_EQUAL(0, HAL_FLASH_Lock_fake.call_count);
        TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
    }
}

void GIVEN_task_rejected_WHEN_abort_logs_THEN_message_contains_error_state_and_connection(void)
{
    init_updater(UPDATER_START_CONNECTING);
    socket_connect_fake.return_val = SOCKET_TASK_REJECTED;
    socket_is_connected_fake.return_val = false;

    updater_tick(&updater);

    const char *msg = (const char *)uart_write_fake.arg1_val;
    TEST_ASSERT_NOT_NULL(strstr(msg, "UPDATER_ERROR_LOGIC"));
    TEST_ASSERT_NOT_NULL(strstr(msg, "UPDATER_START_CONNECTING"));
    TEST_ASSERT_NOT_NULL(strstr(msg, "is_connected=false"));
}

static void notify_connection(bool is_connected)
{
    TEST_ASSERT_NOT_NULL(client.connection_callback);
    client.connection_callback(is_connected, client.context);
}

void GIVEN_UPDATER_CONNECTING_state_WHEN_connected_THEN_transitions_to_START_SEND_GET_FW_VERSION(void)
{
    init_updater(UPDATER_CONNECTING);

    notify_connection(true);

    TEST_ASSERT_EQUAL(UPDATER_START_SEND_GET_FW_VERSION, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
    TEST_ASSERT_EQUAL(0, HAL_FLASH_Lock_fake.call_count);
}

void GIVEN_state_other_than_CONNECTING_WHEN_connected_THEN_nothing_changes(void)
{
    for(UpdaterState s = UPDATER_IDLE; s < __updater_state_count; s++) {
        if(s == UPDATER_CONNECTING) continue;

        init_updater(s);

        notify_connection(true);

        TEST_ASSERT_EQUAL(s, updater.state);
        TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
    }
    TEST_ASSERT_EQUAL(0, HAL_FLASH_Lock_fake.call_count);
}

void GIVEN_NULL_context_WHEN_connection_callback_invoked_THEN_nothing_happens(void)
{
    init_updater(UPDATER_CONNECTING);

    client.connection_callback(true, NULL);
    TEST_ASSERT_EQUAL(UPDATER_CONNECTING, updater.state);

    client.connection_callback(false, NULL);
    TEST_ASSERT_EQUAL(UPDATER_CONNECTING, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
}

void GIVEN_disconnecting_states_AND_no_error_WHEN_disconnected_THEN_transitions_to_FINISHED(void)
{
    UpdaterState states[] = { UPDATER_START_DISCONNECTING, UPDATER_DISCONNECTING };

    for(uint8_t i = 0; i < sizeof(states) / sizeof(states[0]); i++) {
        init_updater(states[i]);
        updater.error = UPDATER_ERROR_NONE;

        notify_connection(false);

        TEST_ASSERT_EQUAL(UPDATER_FINISHED, updater.state);
        TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
    }
    TEST_ASSERT_EQUAL(0, HAL_FLASH_Lock_fake.call_count);
}

void GIVEN_disconnecting_states_AND_error_set_WHEN_disconnected_THEN_transitions_to_ERROR_AND_keeps_error(void)
{
    UpdaterState states[] = { UPDATER_START_DISCONNECTING, UPDATER_DISCONNECTING };

    for(uint8_t i = 0; i < sizeof(states) / sizeof(states[0]); i++) {
        init_updater(states[i]);
        updater.error = UPDATER_ERROR_IMAGE_CORRUPTED;

        notify_connection(false);

        TEST_ASSERT_EQUAL(UPDATER_ERROR, updater.state);
        TEST_ASSERT_EQUAL(UPDATER_ERROR_IMAGE_CORRUPTED, updater.error);
    }
    TEST_ASSERT_EQUAL(0, HAL_FLASH_Lock_fake.call_count);
}

void GIVEN_download_complete_states_WHEN_disconnected_THEN_state_unchanged_AND_no_abort(void)
{
    UpdaterState states[] = {
        UPDATER_VERIFY_STAGING, UPDATER_CPY_STAGING_TO_APP,
        UPDATER_VERIFY_APP, UPDATER_UPDATE_METADATA
    };

    for(uint8_t i = 0; i < sizeof(states) / sizeof(states[0]); i++) {
        init_updater(states[i]);

        notify_connection(false);

        TEST_ASSERT_EQUAL(states[i], updater.state);
        TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
    }
    TEST_ASSERT_EQUAL(0, HAL_FLASH_Lock_fake.call_count);
}

void GIVEN_SAVE_CHUNK_state_AND_last_chunk_WHEN_disconnected_THEN_state_unchanged_AND_no_abort(void)
{
    init_updater(UPDATER_SAVE_CHUNK);
    updater.fw_version_info.total_size = 1000;
    updater.fw_bytes_received = 512;
    updater.fw_chunk_length = 488; // 512 + 488 == total_size

    notify_connection(false);

    TEST_ASSERT_EQUAL(UPDATER_SAVE_CHUNK, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
    TEST_ASSERT_EQUAL(0, HAL_FLASH_Lock_fake.call_count);
}

void GIVEN_SAVE_CHUNK_state_AND_not_last_chunk_WHEN_disconnected_THEN_aborts_with_NETWORK(void)
{
    init_updater(UPDATER_SAVE_CHUNK);
    updater.fw_version_info.total_size = 1000;
    updater.fw_bytes_received = 512;
    updater.fw_chunk_length = 100; // 612 < 1000
    socket_is_connected_fake.return_val = false;

    notify_connection(false);

    TEST_ASSERT_EQUAL(UPDATER_ERROR, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NETWORK, updater.error);
    TEST_ASSERT_EQUAL(1, HAL_FLASH_Lock_fake.call_count);
}

void GIVEN_download_in_progress_states_WHEN_disconnected_THEN_aborts_to_ERROR_with_NETWORK(void)
{
    UpdaterState states[] = {
        UPDATER_START_CONNECTING, UPDATER_CONNECTING,
        UPDATER_START_SEND_GET_FW_VERSION, UPDATER_SENDING_GET_FW_VERSION,
        UPDATER_WAIT_FOR_FW_VERSION_RESPONSE, UPDATER_VERIFY_FW_VERSION,
        UPDATER_ERASE_STAGING, UPDATER_START_SEND_GET_FW_CHUNK,
        UPDATER_SENDING_GET_FW_CHUNK, UPDATER_WAIT_FOR_FW_CHUNK
    };

    for(uint8_t i = 0; i < sizeof(states) / sizeof(states[0]); i++) {
        RESET_FAKE(HAL_FLASH_Lock);
        init_updater(states[i]);
        socket_is_connected_fake.return_val = false;

        notify_connection(false);

        TEST_ASSERT_EQUAL(UPDATER_ERROR, updater.state);
        TEST_ASSERT_EQUAL(UPDATER_ERROR_NETWORK, updater.error);
        TEST_ASSERT_EQUAL(1, HAL_FLASH_Lock_fake.call_count);
    }
}

void GIVEN_connection_lost_during_connecting_WHEN_disconnected_THEN_aborts_with_NETWORK(void)
{
    // connect attempt failed: the socket reports "not connected" while we are still in CONNECTING
    init_updater(UPDATER_CONNECTING);
    socket_is_connected_fake.return_val = false;

    notify_connection(false);

    TEST_ASSERT_EQUAL(UPDATER_ERROR, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NETWORK, updater.error);
}

void GIVEN_idle_error_finished_states_WHEN_disconnected_THEN_nothing_happens(void)
{
    UpdaterState states[] = { UPDATER_IDLE, UPDATER_ERROR, UPDATER_FINISHED };

    for(uint8_t i = 0; i < sizeof(states) / sizeof(states[0]); i++) {
        init_updater(states[i]);

        notify_connection(false);

        TEST_ASSERT_EQUAL(states[i], updater.state);
        TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
    }
    TEST_ASSERT_EQUAL(0, HAL_FLASH_Lock_fake.call_count);
}

void GIVEN_abort_on_disconnect_WHEN_socket_still_reports_connected_THEN_goes_to_START_DISCONNECTING(void)
{
    init_updater(UPDATER_WAIT_FOR_FW_CHUNK);
    socket_is_connected_fake.return_val = true;

    notify_connection(false);

    TEST_ASSERT_EQUAL(UPDATER_START_DISCONNECTING, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NETWORK, updater.error);
}

/* ---------- helpers for the GET_FW_VERSION flow ---------- */

// Any status that is not OK. Replace with a real failure enumerator from socket_client.h if you prefer.
#define SOCKET_FAIL ((SocketStatus)(SOCKET_STATUS_OK + 1))

static void notify_data(SocketStatus status, uint8_t *data, uint16_t length)
{
    TEST_ASSERT_NOT_NULL(client.data_callback);
    client.data_callback(status, data, length, client.context);
}

// Runs one tick from START_SEND_GET_FW_VERSION and returns the send callback the updater passed to socket_send().
static SendCallback start_version_send(void)
{
    init_updater(UPDATER_START_SEND_GET_FW_VERSION);
    get_version_request_fake.return_val = 10;
    socket_send_fake.return_val = SOCKET_TASK_STARTED;

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_SENDING_GET_FW_VERSION, updater.state);
    TEST_ASSERT_NOT_NULL(socket_send_fake.arg3_val);
    return socket_send_fake.arg3_val;
}

static bool parse_version_ok(uint8_t *buffer, uint16_t length, FwVersionInfo *info)
{
    (void)buffer;
    (void)length;
    info->version = 7;
    info->total_size = 2048;
    info->crc32 = 0xDEADBEEFu;
    return true;
}

void GIVEN_START_SEND_GET_FW_VERSION_state_WHEN_task_started_THEN_transitions_to_SENDING_AND_stores_timestamp(void)
{
    init_updater(UPDATER_START_SEND_GET_FW_VERSION);
    get_version_request_fake.return_val = 10;
    socket_send_fake.return_val = SOCKET_TASK_STARTED;
    HAL_GetTick_fake.return_val = 4242;

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_SENDING_GET_FW_VERSION, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
    TEST_ASSERT_EQUAL(4242, updater.request_send_timestamp);
    TEST_ASSERT_EQUAL(10, updater.request_length);

    TEST_ASSERT_EQUAL(1, get_version_request_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(updater.request_buffer, get_version_request_fake.arg0_val);
    TEST_ASSERT_EQUAL(sizeof(updater.request_buffer), get_version_request_fake.arg1_val);

    TEST_ASSERT_EQUAL(1, socket_send_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(&client, socket_send_fake.arg0_val);
    TEST_ASSERT_EQUAL_PTR(updater.request_buffer, socket_send_fake.arg1_val);
    TEST_ASSERT_EQUAL(10, socket_send_fake.arg2_val);
    TEST_ASSERT_NOT_NULL(socket_send_fake.arg3_val);

    TEST_ASSERT_EQUAL(1, socket_tick_fake.call_count);
}

void GIVEN_START_SEND_GET_FW_VERSION_state_WHEN_task_busy_THEN_state_stays_the_same_AND_timestamp_untouched(void)
{
    init_updater(UPDATER_START_SEND_GET_FW_VERSION);
    updater.request_send_timestamp = 1;
    get_version_request_fake.return_val = 10;
    socket_send_fake.return_val = SOCKET_TASK_BUSY;
    HAL_GetTick_fake.return_val = 4242;

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_START_SEND_GET_FW_VERSION, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
    TEST_ASSERT_EQUAL(1, updater.request_send_timestamp);
    TEST_ASSERT_EQUAL(0, HAL_FLASH_Lock_fake.call_count);
}

void GIVEN_START_SEND_GET_FW_VERSION_state_WHEN_task_rejected_THEN_aborts_with_LOGIC(void)
{
    struct { bool connected; UpdaterState expected_state; } cases[] = {
        { false, UPDATER_ERROR },
        { true,  UPDATER_START_DISCONNECTING },
    };

    for(uint8_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        RESET_FAKE(HAL_FLASH_Lock);
        init_updater(UPDATER_START_SEND_GET_FW_VERSION);
        updater.request_send_timestamp = 1;
        get_version_request_fake.return_val = 10;
        socket_send_fake.return_val = SOCKET_TASK_REJECTED;
        socket_is_connected_fake.return_val = cases[i].connected;

        updater_tick(&updater);

        TEST_ASSERT_EQUAL(cases[i].expected_state, updater.state);
        TEST_ASSERT_EQUAL(UPDATER_ERROR_LOGIC, updater.error);
        TEST_ASSERT_EQUAL(1, updater.request_send_timestamp);
        TEST_ASSERT_EQUAL(1, HAL_FLASH_Lock_fake.call_count);
    }
}

void GIVEN_START_SEND_GET_FW_VERSION_state_WHEN_request_length_is_0_THEN_aborts_with_LOGIC_AND_nothing_sent(void)
{
    init_updater(UPDATER_START_SEND_GET_FW_VERSION);
    get_version_request_fake.return_val = 0;
    socket_is_connected_fake.return_val = false;

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_ERROR, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_LOGIC, updater.error);
    TEST_ASSERT_EQUAL(0, socket_send_fake.call_count);
    TEST_ASSERT_EQUAL(1, HAL_FLASH_Lock_fake.call_count);
}

void GIVEN_SENDING_GET_FW_VERSION_state_WHEN_send_callback_OK_THEN_transitions_to_WAIT_FOR_FW_VERSION_RESPONSE(void)
{
    SendCallback cb = start_version_send();
    updater.retries = 2;

    cb(SOCKET_STATUS_OK, &updater);

    TEST_ASSERT_EQUAL(UPDATER_WAIT_FOR_FW_VERSION_RESPONSE, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
    TEST_ASSERT_EQUAL(2, updater.retries);
}

void GIVEN_SENDING_GET_FW_VERSION_state_WHEN_send_callback_fails_AND_retries_left_THEN_retries_incremented_AND_resend_scheduled(void)
{
    for(uint8_t retries = 0; retries < UPDATER_MAX_NET_RETRIES; retries++) {
        RESET_FAKE(HAL_FLASH_Lock);
        SendCallback cb = start_version_send();
        updater.retries = retries;

        cb(SOCKET_FAIL, &updater);

        TEST_ASSERT_EQUAL(UPDATER_START_SEND_GET_FW_VERSION, updater.state);
        TEST_ASSERT_EQUAL(retries + 1, updater.retries);
        TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
        TEST_ASSERT_EQUAL(0, HAL_FLASH_Lock_fake.call_count);
    }
}

void GIVEN_SENDING_GET_FW_VERSION_state_WHEN_send_callback_fails_AND_retries_exhausted_THEN_aborts_with_NETWORK(void)
{
    SendCallback cb = start_version_send();
    updater.retries = UPDATER_MAX_NET_RETRIES;
    socket_is_connected_fake.return_val = false;

    cb(SOCKET_FAIL, &updater);

    TEST_ASSERT_EQUAL(UPDATER_ERROR, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NETWORK, updater.error);
    TEST_ASSERT_EQUAL(UPDATER_MAX_NET_RETRIES, updater.retries);
    TEST_ASSERT_EQUAL(1, HAL_FLASH_Lock_fake.call_count);
}

void GIVEN_state_other_than_SENDING_GET_FW_VERSION_WHEN_send_callback_invoked_THEN_ignored(void)
{
    SendCallback cb = start_version_send();

    for(UpdaterState s = UPDATER_IDLE; s < __updater_state_count; s++) {
        if(s == UPDATER_SENDING_GET_FW_VERSION) continue;

        init_updater(s);
        updater.retries = UPDATER_MAX_NET_RETRIES;

        cb(SOCKET_FAIL, &updater);
        cb(SOCKET_STATUS_OK, &updater);

        TEST_ASSERT_EQUAL(s, updater.state);
        TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
        TEST_ASSERT_EQUAL(UPDATER_MAX_NET_RETRIES, updater.retries);
    }
}

void GIVEN_NULL_context_WHEN_send_callback_invoked_THEN_nothing_happens(void)
{
    SendCallback cb = start_version_send();

    cb(SOCKET_STATUS_OK, NULL);
    cb(SOCKET_FAIL, NULL);

    TEST_ASSERT_EQUAL(UPDATER_SENDING_GET_FW_VERSION, updater.state);
    TEST_ASSERT_EQUAL(0, updater.retries);
}

void GIVEN_send_failed_WHEN_updater_ticked_again_THEN_request_is_sent_again(void)
{
    SendCallback cb = start_version_send();
    TEST_ASSERT_EQUAL(1, socket_send_fake.call_count);

    cb(SOCKET_FAIL, &updater);
    TEST_ASSERT_EQUAL(UPDATER_START_SEND_GET_FW_VERSION, updater.state);

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_SENDING_GET_FW_VERSION, updater.state);
    TEST_ASSERT_EQUAL(2, socket_send_fake.call_count);
    TEST_ASSERT_EQUAL(1, updater.retries);
}

void GIVEN_WAIT_FOR_FW_VERSION_RESPONSE_state_WHEN_valid_response_received_THEN_info_stored_AND_transitions_to_VERIFY_FW_VERSION(void)
{
    uint8_t payload[] = { 0x01, 0x02, 0x03 };
    init_updater(UPDATER_WAIT_FOR_FW_VERSION_RESPONSE);
    updater.retries = 2;
    parse_fw_version_info_fake.custom_fake = parse_version_ok;

    notify_data(SOCKET_STATUS_OK, payload, sizeof(payload));

    TEST_ASSERT_EQUAL(UPDATER_VERIFY_FW_VERSION, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
    TEST_ASSERT_EQUAL(0, updater.retries);
    TEST_ASSERT_EQUAL(7, updater.fw_version_info.version);
    TEST_ASSERT_EQUAL(2048, updater.fw_version_info.total_size);
    TEST_ASSERT_EQUAL_HEX32(0xDEADBEEFu, updater.fw_version_info.crc32);

    TEST_ASSERT_EQUAL(1, parse_fw_version_info_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(payload, parse_fw_version_info_fake.arg0_val);
    TEST_ASSERT_EQUAL(sizeof(payload), parse_fw_version_info_fake.arg1_val);
    TEST_ASSERT_EQUAL_PTR(&updater.fw_version_info, parse_fw_version_info_fake.arg2_val);
}

void GIVEN_WAIT_FOR_FW_VERSION_RESPONSE_state_WHEN_response_unparseable_THEN_aborts_with_NETWORK(void)
{
    uint8_t payload[] = { 0xFF };
    init_updater(UPDATER_WAIT_FOR_FW_VERSION_RESPONSE);
    updater.retries = 1;
    parse_fw_version_info_fake.return_val = false;
    socket_is_connected_fake.return_val = false;

    notify_data(SOCKET_STATUS_OK, payload, sizeof(payload));

    TEST_ASSERT_EQUAL(UPDATER_ERROR, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NETWORK, updater.error);
    TEST_ASSERT_EQUAL(1, updater.retries);
    TEST_ASSERT_EQUAL(1, HAL_FLASH_Lock_fake.call_count);
}

void GIVEN_WAIT_FOR_FW_VERSION_RESPONSE_state_WHEN_error_status_AND_retries_left_THEN_retries_incremented_AND_request_resent(void)
{
    for(uint8_t retries = 0; retries < UPDATER_MAX_NET_RETRIES; retries++) {
        RESET_FAKE(parse_fw_version_info);
        init_updater(UPDATER_WAIT_FOR_FW_VERSION_RESPONSE);
        updater.retries = retries;

        notify_data(SOCKET_FAIL, NULL, 0);

        TEST_ASSERT_EQUAL(UPDATER_START_SEND_GET_FW_VERSION, updater.state);
        TEST_ASSERT_EQUAL(retries + 1, updater.retries);
        TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
        TEST_ASSERT_EQUAL(0, parse_fw_version_info_fake.call_count);
    }
}

void GIVEN_WAIT_FOR_FW_VERSION_RESPONSE_state_WHEN_error_status_AND_retries_exhausted_THEN_aborts_with_NETWORK(void)
{
    init_updater(UPDATER_WAIT_FOR_FW_VERSION_RESPONSE);
    updater.retries = UPDATER_MAX_NET_RETRIES;
    socket_is_connected_fake.return_val = false;

    notify_data(SOCKET_FAIL, NULL, 0);

    TEST_ASSERT_EQUAL(UPDATER_ERROR, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NETWORK, updater.error);
    TEST_ASSERT_EQUAL(0, parse_fw_version_info_fake.call_count);
    TEST_ASSERT_EQUAL(1, HAL_FLASH_Lock_fake.call_count);
}

void GIVEN_WAIT_FOR_FW_VERSION_RESPONSE_state_WHEN_OK_response_AND_retries_at_max_THEN_still_processed(void)
{
    uint8_t payload[] = { 0x01 };
    init_updater(UPDATER_WAIT_FOR_FW_VERSION_RESPONSE);
    updater.retries = UPDATER_MAX_NET_RETRIES;
    parse_fw_version_info_fake.custom_fake = parse_version_ok;

    notify_data(SOCKET_STATUS_OK, payload, sizeof(payload));

    TEST_ASSERT_EQUAL(UPDATER_VERIFY_FW_VERSION, updater.state);
    TEST_ASSERT_EQUAL(0, updater.retries);
}

void GIVEN_state_not_waiting_for_a_response_WHEN_data_received_THEN_aborts_with_NETWORK(void)
{
    uint8_t payload[] = { 0x01 };

    for(UpdaterState s = UPDATER_IDLE; s < __updater_state_count; s++) {
        if(s == UPDATER_WAIT_FOR_FW_VERSION_RESPONSE || s == UPDATER_WAIT_FOR_FW_CHUNK) continue;

        RESET_FAKE(HAL_FLASH_Lock);
        init_updater(s);
        socket_is_connected_fake.return_val = false;

        notify_data(SOCKET_STATUS_OK, payload, sizeof(payload));

        TEST_ASSERT_EQUAL(UPDATER_ERROR, updater.state);
        TEST_ASSERT_EQUAL(UPDATER_ERROR_NETWORK, updater.error);
        TEST_ASSERT_EQUAL(1, HAL_FLASH_Lock_fake.call_count);
    }
    TEST_ASSERT_EQUAL(0, parse_fw_version_info_fake.call_count);
}

void GIVEN_NULL_context_WHEN_data_callback_invoked_THEN_nothing_happens(void)
{
    uint8_t payload[] = { 0x01 };
    init_updater(UPDATER_WAIT_FOR_FW_VERSION_RESPONSE);

    client.data_callback(SOCKET_STATUS_OK, payload, sizeof(payload), NULL);

    TEST_ASSERT_EQUAL(UPDATER_WAIT_FOR_FW_VERSION_RESPONSE, updater.state);
    TEST_ASSERT_EQUAL(0, parse_fw_version_info_fake.call_count);
}

void GIVEN_updater_in_START_SEND_GET_FW_VERSION_WHEN_request_acknowledged_AND_response_received_THEN_reaches_VERIFY_FW_VERSION(void)
{
    uint8_t payload[] = { 0x01, 0x02 };
    HAL_GetTick_fake.return_val = 100;
    SendCallback cb = start_version_send();
    parse_fw_version_info_fake.custom_fake = parse_version_ok;

    cb(SOCKET_STATUS_OK, &updater);
    TEST_ASSERT_EQUAL(UPDATER_WAIT_FOR_FW_VERSION_RESPONSE, updater.state);

    updater_tick(&updater);
    TEST_ASSERT_EQUAL(UPDATER_WAIT_FOR_FW_VERSION_RESPONSE, updater.state);

    notify_data(SOCKET_STATUS_OK, payload, sizeof(payload));

    TEST_ASSERT_EQUAL(UPDATER_VERIFY_FW_VERSION, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
}

void GIVEN_waiting_for_response_WHEN_time_not_elapsed_THEN_state_stays_the_same(void)
{
    UpdaterState states[] = { UPDATER_WAIT_FOR_FW_VERSION_RESPONSE, UPDATER_WAIT_FOR_FW_CHUNK };

    for(uint8_t i = 0; i < sizeof(states) / sizeof(states[0]); i++) {
        init_updater(states[i]);
        updater.request_send_timestamp = 1000;
        HAL_GetTick_fake.return_val = 1500;

        updater_tick(&updater);

        TEST_ASSERT_EQUAL(states[i], updater.state);
        TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
    }
    TEST_ASSERT_EQUAL(0, HAL_FLASH_Lock_fake.call_count);
}

void GIVEN_waiting_for_response_WHEN_exactly_10000ms_elapsed_THEN_still_waiting(void)
{
    UpdaterState states[] = { UPDATER_WAIT_FOR_FW_VERSION_RESPONSE, UPDATER_WAIT_FOR_FW_CHUNK };

    for(uint8_t i = 0; i < sizeof(states) / sizeof(states[0]); i++) {
        init_updater(states[i]);
        updater.request_send_timestamp = 1000;
        HAL_GetTick_fake.return_val = 11000;

        updater_tick(&updater);

        TEST_ASSERT_EQUAL(states[i], updater.state);
        TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
    }
}

void GIVEN_waiting_for_response_WHEN_timeout_exceeded_THEN_aborts_with_RESPONSE_TIMEOUT(void)
{
    UpdaterState states[] = { UPDATER_WAIT_FOR_FW_VERSION_RESPONSE, UPDATER_WAIT_FOR_FW_CHUNK };
    struct { bool connected; UpdaterState expected_state; } cases[] = {
        { false, UPDATER_ERROR },
        { true,  UPDATER_START_DISCONNECTING },
    };

    for(uint8_t i = 0; i < sizeof(states) / sizeof(states[0]); i++) {
        for(uint8_t c = 0; c < sizeof(cases) / sizeof(cases[0]); c++) {
            RESET_FAKE(HAL_FLASH_Lock);
            init_updater(states[i]);
            updater.request_send_timestamp = 1000;
            HAL_GetTick_fake.return_val = 11001;
            socket_is_connected_fake.return_val = cases[c].connected;

            updater_tick(&updater);

            TEST_ASSERT_EQUAL(cases[c].expected_state, updater.state);
            TEST_ASSERT_EQUAL(UPDATER_ERROR_RESPONSE_TIMEOUT, updater.error);
            TEST_ASSERT_EQUAL(1, HAL_FLASH_Lock_fake.call_count);
        }
    }
}

void GIVEN_waiting_for_response_WHEN_tick_counter_wraps_around_THEN_timeout_computed_correctly(void)
{
    init_updater(UPDATER_WAIT_FOR_FW_VERSION_RESPONSE);
    updater.request_send_timestamp = 0xFFFFFFF0u;

    HAL_GetTick_fake.return_val = 9984u;
    updater_tick(&updater);
    TEST_ASSERT_EQUAL(UPDATER_WAIT_FOR_FW_VERSION_RESPONSE, updater.state);

    HAL_GetTick_fake.return_val = 9985u;
    updater_tick(&updater);
    TEST_ASSERT_EQUAL(UPDATER_ERROR, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_RESPONSE_TIMEOUT, updater.error);
}

static Properties mock_props;
static bool mock_props_result;

static bool get_props_mock(Properties *out)
{
    if(!mock_props_result) return false;
    *out = mock_props;
    return true;
}

static void set_props(bool ok, uint8_t app_valid, uint32_t fw_version)
{
    memset(&mock_props, 0, sizeof(mock_props));
    mock_props.app_valid = app_valid;
    mock_props.fw_version = fw_version;
    mock_props_result = ok;
    get_props_fake.custom_fake = get_props_mock;
}

static FLASH_EraseInitTypeDef captured_erase;
static uint32_t *captured_sector_error_ptr;
static HAL_StatusTypeDef erase_result;

static HAL_StatusTypeDef erase_capture(FLASH_EraseInitTypeDef *erase, uint32_t *sector_error)
{
    captured_erase = *erase;
    captured_sector_error_ptr = sector_error;
    return erase_result;
}

static void init_verify_state(uint32_t total_size, uint32_t server_version)
{
    init_updater(UPDATER_VERIFY_FW_VERSION);
    updater.fw_version_info.total_size = total_size;
    updater.fw_version_info.version = server_version;
}

void GIVEN_VERIFY_FW_VERSION_state_WHEN_total_size_is_0_THEN_aborts_with_IMAGE_0_SIZE(void)
{
    init_verify_state(0, 5);
    socket_is_connected_fake.return_val = false;

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_ERROR, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_IMAGE_0_SIZE, updater.error);
    TEST_ASSERT_EQUAL(0, get_props_fake.call_count);
    TEST_ASSERT_EQUAL(1, HAL_FLASH_Lock_fake.call_count);
    TEST_ASSERT_EQUAL(1, socket_tick_fake.call_count);
}

void GIVEN_VERIFY_FW_VERSION_state_WHEN_total_size_exceeds_app_area_THEN_aborts_with_IMAGE_TOO_LARGE(void)
{
    init_verify_state(FLASH_APP_LEN + 1, 5);
    socket_is_connected_fake.return_val = false;

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_ERROR, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_IMAGE_TOO_LARGE, updater.error);
    TEST_ASSERT_EQUAL(0, get_props_fake.call_count);
    TEST_ASSERT_EQUAL(1, HAL_FLASH_Lock_fake.call_count);
}

void GIVEN_VERIFY_FW_VERSION_state_WHEN_total_size_is_exactly_app_area_THEN_accepted(void)
{
    init_verify_state(FLASH_APP_LEN, 5);
    set_props(true, 0, 0);

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_ERASE_STAGING, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
}

void GIVEN_VERIFY_FW_VERSION_state_WHEN_total_size_is_1_THEN_accepted(void)
{
    init_verify_state(1, 5);
    set_props(true, 0, 0);

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_ERASE_STAGING, updater.state);
}

void GIVEN_VERIFY_FW_VERSION_state_WHEN_size_invalid_AND_socket_connected_THEN_goes_to_START_DISCONNECTING(void)
{
    init_verify_state(0, 5);
    socket_is_connected_fake.return_val = true;

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_START_DISCONNECTING, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_IMAGE_0_SIZE, updater.error);
}

void GIVEN_VERIFY_FW_VERSION_state_WHEN_get_props_fails_THEN_aborts_with_FLASH(void)
{
    init_verify_state(2048, 5);
    set_props(false, 0, 0);
    socket_is_connected_fake.return_val = false;

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_ERROR, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_FLASH, updater.error);
    TEST_ASSERT_EQUAL(1, get_props_fake.call_count);
    TEST_ASSERT_EQUAL(1, HAL_FLASH_Lock_fake.call_count);
}

void GIVEN_VERIFY_FW_VERSION_state_WHEN_update_needed_THEN_transitions_to_ERASE_STAGING(void)
{
    struct { uint8_t app_valid; uint32_t local; uint32_t server; } cases[] = {
        { 1, 1, 2 }, // newer on the server
        { 1, 0, 1 },
        { 0, 5, 2 }, // app not valid: update even though local version is newer
        { 0, 2, 2 }, // ... or equal
        { 0, 0, 0 }, // blank device
    };

    for(uint8_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        RESET_FAKE(HAL_FLASH_Lock);
        init_verify_state(2048, cases[i].server);
        set_props(true, cases[i].app_valid, cases[i].local);

        updater_tick(&updater);

        TEST_ASSERT_EQUAL(UPDATER_ERASE_STAGING, updater.state);
        TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
        TEST_ASSERT_EQUAL(0, HAL_FLASH_Lock_fake.call_count);
    }
}

void GIVEN_VERIFY_FW_VERSION_state_WHEN_update_not_needed_THEN_transitions_to_START_DISCONNECTING_without_error(void)
{
    struct { uint32_t local; uint32_t server; } cases[] = {
        { 2, 2 }, // same version
        { 3, 2 }, // local is newer
    };

    for(uint8_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        RESET_FAKE(HAL_FLASH_Lock);
        init_verify_state(2048, cases[i].server);
        set_props(true, 1, cases[i].local);

        updater_tick(&updater);

        TEST_ASSERT_EQUAL(UPDATER_START_DISCONNECTING, updater.state);
        TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error); // not an abort
        TEST_ASSERT_EQUAL(0, HAL_FLASH_Lock_fake.call_count);
    }
}

void GIVEN_VERIFY_FW_VERSION_state_WHEN_update_not_needed_THEN_flash_not_touched(void)
{
    init_verify_state(2048, 2);
    set_props(true, 1, 2);

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(0, HAL_FLASH_Unlock_fake.call_count);
    TEST_ASSERT_EQUAL(0, HAL_FLASHEx_Erase_fake.call_count);
    TEST_ASSERT_EQUAL(0, save_props_fake.call_count);
}

void GIVEN_ERASE_STAGING_state_WHEN_flash_unlock_fails_THEN_aborts_with_FLASH_AND_nothing_erased(void)
{
    init_updater(UPDATER_ERASE_STAGING);
    HAL_FLASH_Unlock_fake.return_val = HAL_ERROR;
    socket_is_connected_fake.return_val = false;

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_ERROR, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_FLASH, updater.error);
    TEST_ASSERT_EQUAL(0, HAL_FLASHEx_Erase_fake.call_count);
    TEST_ASSERT_EQUAL(1, HAL_FLASH_Lock_fake.call_count);
}

void GIVEN_ERASE_STAGING_state_WHEN_erase_fails_THEN_aborts_with_FLASH_AND_flash_locked(void)
{
    init_updater(UPDATER_ERASE_STAGING);
    HAL_FLASH_Unlock_fake.return_val = HAL_OK;
    erase_result = HAL_ERROR;
    HAL_FLASHEx_Erase_fake.custom_fake = erase_capture;
    socket_is_connected_fake.return_val = false;

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_ERROR, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_FLASH, updater.error);
    TEST_ASSERT_EQUAL(1, HAL_FLASHEx_Erase_fake.call_count);
    TEST_ASSERT_EQUAL(1, HAL_FLASH_Lock_fake.call_count); // locked once, by the abort
}

void GIVEN_ERASE_STAGING_state_WHEN_flash_fails_AND_socket_connected_THEN_goes_to_START_DISCONNECTING(void)
{
    init_updater(UPDATER_ERASE_STAGING);
    HAL_FLASH_Unlock_fake.return_val = HAL_ERROR;
    socket_is_connected_fake.return_val = true;

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_START_DISCONNECTING, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_FLASH, updater.error);
}

void GIVEN_ERASE_STAGING_state_WHEN_erase_succeeds_THEN_erases_staging_sectors_AND_locks_flash_AND_transitions_to_START_SEND_GET_FW_CHUNK(void)
{
    init_updater(UPDATER_ERASE_STAGING);
    HAL_FLASH_Unlock_fake.return_val = HAL_OK;
    erase_result = HAL_OK;
    memset(&captured_erase, 0, sizeof(captured_erase));
    captured_sector_error_ptr = NULL;
    HAL_FLASHEx_Erase_fake.custom_fake = erase_capture;

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_START_SEND_GET_FW_CHUNK, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);

    TEST_ASSERT_EQUAL(1, HAL_FLASH_Unlock_fake.call_count);
    TEST_ASSERT_EQUAL(1, HAL_FLASHEx_Erase_fake.call_count);
    TEST_ASSERT_EQUAL(1, HAL_FLASH_Lock_fake.call_count);

    // sectors 6 and 7 are the staging area; sectors 4 and 5 are the app and must not be touched
    TEST_ASSERT_EQUAL(FLASH_TYPEERASE_SECTORS, captured_erase.TypeErase);
    TEST_ASSERT_EQUAL(FLASH_SECTOR_6, captured_erase.Sector);
    TEST_ASSERT_EQUAL(2, captured_erase.NbSectors);
    TEST_ASSERT_EQUAL(FLASH_VOLTAGE_RANGE_3, captured_erase.VoltageRange);
    TEST_ASSERT_NOT_NULL(captured_sector_error_ptr);
}

void GIVEN_VERIFY_FW_VERSION_state_WHEN_update_needed_THEN_two_ticks_reach_START_SEND_GET_FW_CHUNK(void)
{
    init_verify_state(2048, 5);
    set_props(true, 1, 3);
    HAL_FLASH_Unlock_fake.return_val = HAL_OK;
    erase_result = HAL_OK;
    HAL_FLASHEx_Erase_fake.custom_fake = erase_capture;

    updater_tick(&updater);
    TEST_ASSERT_EQUAL(UPDATER_ERASE_STAGING, updater.state);

    updater_tick(&updater);
    TEST_ASSERT_EQUAL(UPDATER_START_SEND_GET_FW_CHUNK, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
}

void GIVEN_ERASE_STAGING_state_WHEN_ticked_THEN_socket_ticked_once(void)
{
    init_updater(UPDATER_ERASE_STAGING);
    HAL_FLASH_Unlock_fake.return_val = HAL_OK;
    erase_result = HAL_OK;
    HAL_FLASHEx_Erase_fake.custom_fake = erase_capture;

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(1, socket_tick_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(&client, socket_tick_fake.arg0_val);
}

static bool mock_chunk_result;
static uint16_t mock_chunk_length;

static bool parse_chunk_mock(uint8_t *buffer, uint16_t length, uint16_t max_length, uint8_t *chunk, uint16_t *chunk_length)
{
    (void)buffer;
    (void)length;
    (void)max_length;
    (void)chunk;
    *chunk_length = mock_chunk_length;
    return mock_chunk_result;
}

static void set_chunk_response(bool ok, uint16_t chunk_len)
{
    mock_chunk_result = ok;
    mock_chunk_length = chunk_len;
    parse_fw_chunk_fake.custom_fake = parse_chunk_mock;
}

static void init_chunk_request_state(uint32_t total_size, uint32_t bytes_received)
{
    init_updater(UPDATER_START_SEND_GET_FW_CHUNK);
    updater.fw_version_info.total_size = total_size;
    updater.fw_bytes_received = bytes_received;
    get_fw_chunk_request_fake.return_val = 12;
    socket_send_fake.return_val = SOCKET_TASK_STARTED;
}

static SendCallback start_chunk_send(void)
{
    init_chunk_request_state(4096, 0);

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_SENDING_GET_FW_CHUNK, updater.state);
    TEST_ASSERT_NOT_NULL(socket_send_fake.arg3_val);
    return socket_send_fake.arg3_val;
}

static void init_chunk_wait_state(uint32_t total_size, uint32_t bytes_received)
{
    init_updater(UPDATER_WAIT_FOR_FW_CHUNK);
    updater.fw_version_info.total_size = total_size;
    updater.fw_bytes_received = bytes_received;
}

static void init_save_chunk_state(uint32_t total_size, uint32_t bytes_received, uint16_t chunk_len)
{
    init_updater(UPDATER_SAVE_CHUNK);
    updater.fw_version_info.total_size = total_size;
    updater.fw_bytes_received = bytes_received;
    updater.fw_chunk_length = chunk_len;
    memset(updater.fw_chunk, 0xA5, sizeof(updater.fw_chunk));
    HAL_FLASH_Unlock_fake.return_val = HAL_OK;
    flash_write_fake.return_val = true;
}

void GIVEN_START_SEND_GET_FW_CHUNK_state_WHEN_task_started_THEN_transitions_to_SENDING_AND_stores_timestamp(void)
{
    init_chunk_request_state(4096, 1024);
    HAL_GetTick_fake.return_val = 4242;

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_SENDING_GET_FW_CHUNK, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
    TEST_ASSERT_EQUAL(4242, updater.request_send_timestamp);
    TEST_ASSERT_EQUAL(12, updater.request_length);

    // request asks for the next chunk, built into the updater's own buffer
    TEST_ASSERT_EQUAL(1, get_fw_chunk_request_fake.call_count);
    TEST_ASSERT_EQUAL(1024, get_fw_chunk_request_fake.arg0_val); // offset
    TEST_ASSERT_EQUAL(1024, get_fw_chunk_request_fake.arg1_val); // length
    TEST_ASSERT_EQUAL_PTR(updater.request_buffer, get_fw_chunk_request_fake.arg2_val);
    TEST_ASSERT_EQUAL(sizeof(updater.request_buffer), get_fw_chunk_request_fake.arg3_val);

    TEST_ASSERT_EQUAL(1, socket_send_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(&client, socket_send_fake.arg0_val);
    TEST_ASSERT_EQUAL_PTR(updater.request_buffer, socket_send_fake.arg1_val);
    TEST_ASSERT_EQUAL(12, socket_send_fake.arg2_val);
    TEST_ASSERT_NOT_NULL(socket_send_fake.arg3_val);

    TEST_ASSERT_EQUAL(1, socket_tick_fake.call_count);
}

void GIVEN_START_SEND_GET_FW_CHUNK_state_WHEN_ticked_THEN_requested_chunk_size_is_clamped_to_remaining_bytes(void)
{
    struct { uint32_t total; uint32_t received; uint16_t expected; } cases[] = {
        { 5000, 0,    1024 }, // plenty left: full chunk
        { 5000, 4096, 904  }, // last, partial chunk
        { 1024, 0,    1024 }, // exactly one full chunk
        { 1025, 1024, 1    }, // a single byte left
        { 100,  0,    100  }, // image smaller than one chunk
    };

    for(uint8_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        init_chunk_request_state(cases[i].total, cases[i].received);

        updater_tick(&updater);

        TEST_ASSERT_EQUAL(cases[i].received, get_fw_chunk_request_fake.arg0_val);
        TEST_ASSERT_EQUAL(cases[i].expected, get_fw_chunk_request_fake.arg1_val);
    }
}

void GIVEN_START_SEND_GET_FW_CHUNK_state_WHEN_task_busy_THEN_state_stays_the_same_AND_timestamp_untouched(void)
{
    init_chunk_request_state(4096, 0);
    updater.request_send_timestamp = 1;
    socket_send_fake.return_val = SOCKET_TASK_BUSY;
    HAL_GetTick_fake.return_val = 4242;

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_START_SEND_GET_FW_CHUNK, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
    TEST_ASSERT_EQUAL(1, updater.request_send_timestamp);
    TEST_ASSERT_EQUAL(0, HAL_FLASH_Lock_fake.call_count);
}

void GIVEN_START_SEND_GET_FW_CHUNK_state_WHEN_task_rejected_THEN_aborts_with_LOGIC(void)
{
    struct { bool connected; UpdaterState expected_state; } cases[] = {
        { false, UPDATER_ERROR },
        { true,  UPDATER_START_DISCONNECTING },
    };

    for(uint8_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        RESET_FAKE(HAL_FLASH_Lock);
        init_chunk_request_state(4096, 0);
        updater.request_send_timestamp = 1;
        socket_send_fake.return_val = SOCKET_TASK_REJECTED;
        socket_is_connected_fake.return_val = cases[i].connected;

        updater_tick(&updater);

        TEST_ASSERT_EQUAL(cases[i].expected_state, updater.state);
        TEST_ASSERT_EQUAL(UPDATER_ERROR_LOGIC, updater.error);
        TEST_ASSERT_EQUAL(1, updater.request_send_timestamp);
        TEST_ASSERT_EQUAL(1, HAL_FLASH_Lock_fake.call_count);
    }
}

void GIVEN_START_SEND_GET_FW_CHUNK_state_WHEN_request_length_is_0_THEN_aborts_with_LOGIC_AND_nothing_sent(void)
{
    init_chunk_request_state(4096, 0);
    get_fw_chunk_request_fake.return_val = 0;
    socket_is_connected_fake.return_val = false;

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_ERROR, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_LOGIC, updater.error);
    TEST_ASSERT_EQUAL(0, socket_send_fake.call_count);
    TEST_ASSERT_EQUAL(1, HAL_FLASH_Lock_fake.call_count);
}

void GIVEN_SENDING_GET_FW_CHUNK_state_WHEN_send_callback_OK_THEN_transitions_to_WAIT_FOR_FW_CHUNK(void)
{
    SendCallback cb = start_chunk_send();
    updater.retries = 2;

    cb(SOCKET_STATUS_OK, &updater);

    TEST_ASSERT_EQUAL(UPDATER_WAIT_FOR_FW_CHUNK, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
    TEST_ASSERT_EQUAL(2, updater.retries); // reset only after a valid response
}

void GIVEN_SENDING_GET_FW_CHUNK_state_WHEN_send_callback_fails_AND_retries_left_THEN_retries_incremented_AND_resend_scheduled(void)
{
    for(uint8_t retries = 0; retries < UPDATER_MAX_NET_RETRIES; retries++) {
        RESET_FAKE(HAL_FLASH_Lock);
        SendCallback cb = start_chunk_send();
        updater.retries = retries;

        cb(SOCKET_FAIL, &updater);

        TEST_ASSERT_EQUAL(UPDATER_START_SEND_GET_FW_CHUNK, updater.state);
        TEST_ASSERT_EQUAL(retries + 1, updater.retries);
        TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
        TEST_ASSERT_EQUAL(0, HAL_FLASH_Lock_fake.call_count);
    }
}

void GIVEN_SENDING_GET_FW_CHUNK_state_WHEN_send_callback_fails_AND_retries_exhausted_THEN_aborts_with_NETWORK(void)
{
    SendCallback cb = start_chunk_send();
    updater.retries = UPDATER_MAX_NET_RETRIES;
    socket_is_connected_fake.return_val = false;

    cb(SOCKET_FAIL, &updater);

    TEST_ASSERT_EQUAL(UPDATER_ERROR, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NETWORK, updater.error);
    TEST_ASSERT_EQUAL(UPDATER_MAX_NET_RETRIES, updater.retries);
    TEST_ASSERT_EQUAL(1, HAL_FLASH_Lock_fake.call_count);
}

void GIVEN_state_other_than_SENDING_GET_FW_CHUNK_WHEN_chunk_send_callback_invoked_THEN_ignored(void)
{
    SendCallback cb = start_chunk_send();

    for(UpdaterState s = UPDATER_IDLE; s < __updater_state_count; s++) {
        if(s == UPDATER_SENDING_GET_FW_CHUNK) continue;

        init_updater(s);
        updater.retries = UPDATER_MAX_NET_RETRIES; // a failure would abort if it were not ignored

        cb(SOCKET_FAIL, &updater);
        cb(SOCKET_STATUS_OK, &updater);

        TEST_ASSERT_EQUAL(s, updater.state);
        TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
        TEST_ASSERT_EQUAL(UPDATER_MAX_NET_RETRIES, updater.retries);
    }
}

void GIVEN_NULL_context_WHEN_chunk_send_callback_invoked_THEN_nothing_happens(void)
{
    SendCallback cb = start_chunk_send();

    cb(SOCKET_STATUS_OK, NULL);
    cb(SOCKET_FAIL, NULL);

    TEST_ASSERT_EQUAL(UPDATER_SENDING_GET_FW_CHUNK, updater.state);
    TEST_ASSERT_EQUAL(0, updater.retries);
}

void GIVEN_chunk_send_failed_WHEN_updater_ticked_again_THEN_request_is_sent_again(void)
{
    SendCallback cb = start_chunk_send();
    TEST_ASSERT_EQUAL(1, socket_send_fake.call_count);

    cb(SOCKET_FAIL, &updater);
    TEST_ASSERT_EQUAL(UPDATER_START_SEND_GET_FW_CHUNK, updater.state);

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_SENDING_GET_FW_CHUNK, updater.state);
    TEST_ASSERT_EQUAL(2, socket_send_fake.call_count);
    TEST_ASSERT_EQUAL(1, updater.retries);
}

void GIVEN_WAIT_FOR_FW_CHUNK_state_WHEN_valid_chunk_received_THEN_transitions_to_SAVE_CHUNK_AND_retries_reset(void)
{
    uint8_t payload[] = { 0x01, 0x02, 0x03 };
    init_chunk_wait_state(4096, 1024);
    updater.retries = 2;
    set_chunk_response(true, 1024);

    notify_data(SOCKET_STATUS_OK, payload, sizeof(payload));

    TEST_ASSERT_EQUAL(UPDATER_SAVE_CHUNK, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
    TEST_ASSERT_EQUAL(0, updater.retries);
    TEST_ASSERT_EQUAL(1024, updater.fw_chunk_length);
    TEST_ASSERT_EQUAL(1024, updater.fw_bytes_received); // counted only after it is saved

    TEST_ASSERT_EQUAL(1, parse_fw_chunk_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(payload, parse_fw_chunk_fake.arg0_val);
    TEST_ASSERT_EQUAL(sizeof(payload), parse_fw_chunk_fake.arg1_val);
    TEST_ASSERT_EQUAL(sizeof(updater.fw_chunk), parse_fw_chunk_fake.arg2_val);
    TEST_ASSERT_EQUAL_PTR(updater.fw_chunk, parse_fw_chunk_fake.arg3_val);
    TEST_ASSERT_EQUAL_PTR(&updater.fw_chunk_length, parse_fw_chunk_fake.arg4_val);
}

void GIVEN_WAIT_FOR_FW_CHUNK_state_WHEN_chunk_completes_the_image_exactly_THEN_accepted(void)
{
    uint8_t payload[] = { 0x01 };
    init_chunk_wait_state(1500, 1024);
    set_chunk_response(true, 476); // 1024 + 476 == 1500

    notify_data(SOCKET_STATUS_OK, payload, sizeof(payload));

    TEST_ASSERT_EQUAL(UPDATER_SAVE_CHUNK, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
}

void GIVEN_WAIT_FOR_FW_CHUNK_state_WHEN_chunk_received_THEN_progress_is_logged(void)
{
    uint8_t payload[] = { 0x01 };
    init_chunk_wait_state(4096, 1536);
    set_chunk_response(true, 512);

    notify_data(SOCKET_STATUS_OK, payload, sizeof(payload));

    const char *msg = (const char *)uart_write_fake.arg1_val;
    TEST_ASSERT_NOT_NULL(strstr(msg, "Received 2048/4096 bytes [50%]"));
}

void GIVEN_WAIT_FOR_FW_CHUNK_state_WHEN_chunk_unparseable_THEN_aborts_with_NETWORK(void)
{
    uint8_t payload[] = { 0xFF };
    init_chunk_wait_state(4096, 1024);
    updater.retries = 1;
    set_chunk_response(false, 0);
    socket_is_connected_fake.return_val = false;

    notify_data(SOCKET_STATUS_OK, payload, sizeof(payload));

    TEST_ASSERT_EQUAL(UPDATER_ERROR, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NETWORK, updater.error);
    TEST_ASSERT_EQUAL(1, updater.retries); // a parse failure is not retried
    TEST_ASSERT_EQUAL(1024, updater.fw_bytes_received);
    TEST_ASSERT_EQUAL(1, HAL_FLASH_Lock_fake.call_count);
}

void GIVEN_WAIT_FOR_FW_CHUNK_state_WHEN_chunk_length_is_0_THEN_aborts_with_NETWORK(void)
{
    uint8_t payload[] = { 0x01 };
    init_chunk_wait_state(4096, 1024);
    set_chunk_response(true, 0);
    socket_is_connected_fake.return_val = false;

    notify_data(SOCKET_STATUS_OK, payload, sizeof(payload));

    TEST_ASSERT_EQUAL(UPDATER_ERROR, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NETWORK, updater.error);
    TEST_ASSERT_EQUAL(1, HAL_FLASH_Lock_fake.call_count);
}

void GIVEN_WAIT_FOR_FW_CHUNK_state_WHEN_chunk_exceeds_total_size_THEN_aborts_with_NETWORK(void)
{
    uint8_t payload[] = { 0x01 };
    init_chunk_wait_state(1500, 1024);
    set_chunk_response(true, 477); // 1024 + 477 == 1501, one byte too many
    socket_is_connected_fake.return_val = false;

    notify_data(SOCKET_STATUS_OK, payload, sizeof(payload));

    TEST_ASSERT_EQUAL(UPDATER_ERROR, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NETWORK, updater.error);
    TEST_ASSERT_EQUAL(1024, updater.fw_bytes_received);
    TEST_ASSERT_EQUAL(1, HAL_FLASH_Lock_fake.call_count);
}

void GIVEN_WAIT_FOR_FW_CHUNK_state_WHEN_error_status_AND_retries_left_THEN_retries_incremented_AND_request_resent(void)
{
    for(uint8_t retries = 0; retries < UPDATER_MAX_NET_RETRIES; retries++) {
        RESET_FAKE(parse_fw_chunk);
        init_chunk_wait_state(4096, 1024);
        updater.retries = retries;

        notify_data(SOCKET_FAIL, NULL, 0);

        TEST_ASSERT_EQUAL(UPDATER_START_SEND_GET_FW_CHUNK, updater.state);
        TEST_ASSERT_EQUAL(retries + 1, updater.retries);
        TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
        TEST_ASSERT_EQUAL(1024, updater.fw_bytes_received);
        TEST_ASSERT_EQUAL(0, parse_fw_chunk_fake.call_count);
    }
}

void GIVEN_WAIT_FOR_FW_CHUNK_state_WHEN_error_status_AND_retries_exhausted_THEN_aborts_with_NETWORK(void)
{
    init_chunk_wait_state(4096, 1024);
    updater.retries = UPDATER_MAX_NET_RETRIES;
    socket_is_connected_fake.return_val = false;

    notify_data(SOCKET_FAIL, NULL, 0);

    TEST_ASSERT_EQUAL(UPDATER_ERROR, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NETWORK, updater.error);
    TEST_ASSERT_EQUAL(0, parse_fw_chunk_fake.call_count);
    TEST_ASSERT_EQUAL(1, HAL_FLASH_Lock_fake.call_count);
}

void GIVEN_WAIT_FOR_FW_CHUNK_state_WHEN_OK_chunk_AND_retries_at_max_THEN_still_processed(void)
{
    uint8_t payload[] = { 0x01 };
    init_chunk_wait_state(4096, 1024);
    updater.retries = UPDATER_MAX_NET_RETRIES; // limit is only enforced on failures
    set_chunk_response(true, 1024);

    notify_data(SOCKET_STATUS_OK, payload, sizeof(payload));

    TEST_ASSERT_EQUAL(UPDATER_SAVE_CHUNK, updater.state);
    TEST_ASSERT_EQUAL(0, updater.retries);
}

void GIVEN_SAVE_CHUNK_state_WHEN_more_bytes_expected_THEN_chunk_written_AND_transitions_to_START_SEND_GET_FW_CHUNK(void)
{
    init_save_chunk_state(4096, 0, 1024);

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_START_SEND_GET_FW_CHUNK, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
    TEST_ASSERT_EQUAL(1024, updater.fw_bytes_received);

    TEST_ASSERT_EQUAL(1, HAL_FLASH_Unlock_fake.call_count);
    TEST_ASSERT_EQUAL(1, flash_write_fake.call_count);
    TEST_ASSERT_EQUAL_HEX32(FLASH_STAGING_ADDR, flash_write_fake.arg0_val);
    TEST_ASSERT_EQUAL_PTR(updater.fw_chunk, flash_write_fake.arg1_val);
    TEST_ASSERT_EQUAL(1024, flash_write_fake.arg2_val);
    TEST_ASSERT_EQUAL(1, HAL_FLASH_Lock_fake.call_count);
    TEST_ASSERT_EQUAL(1, socket_tick_fake.call_count);
}

void GIVEN_SAVE_CHUNK_state_WHEN_chunk_is_not_the_first_THEN_written_at_staging_address_plus_offset(void)
{
    init_save_chunk_state(4096, 2048, 1024);

    updater_tick(&updater);

    TEST_ASSERT_EQUAL_HEX32(FLASH_STAGING_ADDR + 2048, flash_write_fake.arg0_val);
    TEST_ASSERT_EQUAL(3072, updater.fw_bytes_received);
    TEST_ASSERT_EQUAL(UPDATER_START_SEND_GET_FW_CHUNK, updater.state);
}

void GIVEN_SAVE_CHUNK_state_WHEN_last_chunk_saved_THEN_transitions_to_VERIFY_STAGING(void)
{
    init_save_chunk_state(1500, 1024, 476);

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_VERIFY_STAGING, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
    TEST_ASSERT_EQUAL(1500, updater.fw_bytes_received);
    TEST_ASSERT_EQUAL(476, flash_write_fake.arg2_val);
    TEST_ASSERT_EQUAL(1, HAL_FLASH_Lock_fake.call_count);
}

void GIVEN_SAVE_CHUNK_state_WHEN_flash_unlock_fails_THEN_aborts_with_FLASH_AND_nothing_written(void)
{
    init_save_chunk_state(4096, 0, 1024);
    HAL_FLASH_Unlock_fake.return_val = HAL_ERROR;
    socket_is_connected_fake.return_val = false;

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_ERROR, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_FLASH, updater.error);
    TEST_ASSERT_EQUAL(0, flash_write_fake.call_count);
    TEST_ASSERT_EQUAL(0, updater.fw_bytes_received);
    TEST_ASSERT_EQUAL(1, HAL_FLASH_Lock_fake.call_count);
}

void GIVEN_SAVE_CHUNK_state_WHEN_flash_write_fails_THEN_aborts_with_FLASH_AND_progress_not_advanced(void)
{
    struct { bool connected; UpdaterState expected_state; } cases[] = {
        { false, UPDATER_ERROR },
        { true,  UPDATER_START_DISCONNECTING },
    };

    for(uint8_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        RESET_FAKE(HAL_FLASH_Lock);
        init_save_chunk_state(4096, 1024, 1024);
        flash_write_fake.return_val = false;
        socket_is_connected_fake.return_val = cases[i].connected;

        updater_tick(&updater);

        TEST_ASSERT_EQUAL(cases[i].expected_state, updater.state);
        TEST_ASSERT_EQUAL(UPDATER_ERROR_FLASH, updater.error);
        TEST_ASSERT_EQUAL(1024, updater.fw_bytes_received);
        TEST_ASSERT_EQUAL(1, HAL_FLASH_Lock_fake.call_count); // locked once, by the abort
    }
}

void GIVEN_image_of_two_chunks_WHEN_updater_ticked_through_the_download_THEN_reaches_VERIFY_STAGING(void)
{
    uint8_t payload[] = { 0x01 };
    init_chunk_request_state(1500, 0);
    HAL_FLASH_Unlock_fake.return_val = HAL_OK;
    flash_write_fake.return_val = true;

    // chunk 1
    updater_tick(&updater);
    TEST_ASSERT_EQUAL(UPDATER_SENDING_GET_FW_CHUNK, updater.state);
    SendCallback cb = socket_send_fake.arg3_val;
    cb(SOCKET_STATUS_OK, &updater);
    TEST_ASSERT_EQUAL(UPDATER_WAIT_FOR_FW_CHUNK, updater.state);
    set_chunk_response(true, 1024);
    notify_data(SOCKET_STATUS_OK, payload, sizeof(payload));
    TEST_ASSERT_EQUAL(UPDATER_SAVE_CHUNK, updater.state);
    updater_tick(&updater);
    TEST_ASSERT_EQUAL(UPDATER_START_SEND_GET_FW_CHUNK, updater.state);
    TEST_ASSERT_EQUAL(1024, updater.fw_bytes_received);

    // chunk 2
    updater_tick(&updater);
    TEST_ASSERT_EQUAL(UPDATER_SENDING_GET_FW_CHUNK, updater.state);
    cb = socket_send_fake.arg3_val;
    cb(SOCKET_STATUS_OK, &updater);
    set_chunk_response(true, 476);
    notify_data(SOCKET_STATUS_OK, payload, sizeof(payload));
    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_VERIFY_STAGING, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
    TEST_ASSERT_EQUAL(1500, updater.fw_bytes_received);

    // requests: offset 0 / 1024 bytes, then offset 1024 / 476 bytes
    TEST_ASSERT_EQUAL(2, get_fw_chunk_request_fake.call_count);
    TEST_ASSERT_EQUAL(0,    get_fw_chunk_request_fake.arg0_history[0]);
    TEST_ASSERT_EQUAL(1024, get_fw_chunk_request_fake.arg1_history[0]);
    TEST_ASSERT_EQUAL(1024, get_fw_chunk_request_fake.arg0_history[1]);
    TEST_ASSERT_EQUAL(476,  get_fw_chunk_request_fake.arg1_history[1]);

    // writes: contiguous in staging
    TEST_ASSERT_EQUAL(2, flash_write_fake.call_count);
    TEST_ASSERT_EQUAL_HEX32(FLASH_STAGING_ADDR,        flash_write_fake.arg0_history[0]);
    TEST_ASSERT_EQUAL(1024,                            flash_write_fake.arg2_history[0]);
    TEST_ASSERT_EQUAL_HEX32(FLASH_STAGING_ADDR + 1024, flash_write_fake.arg0_history[1]);
    TEST_ASSERT_EQUAL(476,                             flash_write_fake.arg2_history[1]);
}

#define GOOD_CRC 0xCAFEBABEu
#define BAD_CRC  0x0BADF00Du

static Properties saved_props;
static bool save_props_result;

static bool save_props_capture(Properties *props)
{
    saved_props = *props;
    return save_props_result;
}

static void set_save_props(bool ok)
{
    memset(&saved_props, 0xEE, sizeof(saved_props));
    save_props_result = ok;
    save_props_fake.custom_fake = save_props_capture;
}

static void init_verify_staging_state(uint32_t total_size, uint32_t expected_crc)
{
    init_updater(UPDATER_VERIFY_STAGING);
    updater.fw_version_info.total_size = total_size;
    updater.fw_version_info.crc32 = expected_crc;
    updater.fw_bytes_received = total_size;
    updater.fw_chunk_length = 512; // must be cleared when the download is repeated
}

static void init_copy_state(uint32_t total_size)
{
    init_updater(UPDATER_CPY_STAGING_TO_APP);
    updater.fw_version_info.total_size = total_size;
    updater.fw_bytes_received = total_size;

    set_props(true, 1, 3);
    set_save_props(true);
    HAL_FLASH_Unlock_fake.return_val = HAL_OK;
    erase_result = HAL_OK;
    memset(&captured_erase, 0, sizeof(captured_erase));
    HAL_FLASHEx_Erase_fake.custom_fake = erase_capture;
    flash_write_fake.return_val = true;
}

static void init_verify_app_state(uint32_t total_size, uint32_t expected_crc)
{
    init_updater(UPDATER_VERIFY_APP);
    updater.fw_version_info.total_size = total_size;
    updater.fw_version_info.crc32 = expected_crc;
}

static void init_metadata_state(uint32_t version, uint32_t total_size, uint32_t crc)
{
    init_updater(UPDATER_UPDATE_METADATA);
    updater.fw_version_info.version = version;
    updater.fw_version_info.total_size = total_size;
    updater.fw_version_info.crc32 = crc;
    set_props(true, 0, 1);
    set_save_props(true);
}

void GIVEN_VERIFY_STAGING_state_WHEN_crc_matches_THEN_transitions_to_CPY_STAGING_TO_APP_AND_verify_retries_reset(void)
{
    init_verify_staging_state(2048, GOOD_CRC);
    updater.verify_retries = 2;
    crc32_calc_fake.return_val = GOOD_CRC;

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_CPY_STAGING_TO_APP, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
    TEST_ASSERT_EQUAL(0, updater.verify_retries);
    TEST_ASSERT_EQUAL(2048, updater.fw_bytes_received);

    // crc is computed over the staging area, for the announced size only
    TEST_ASSERT_EQUAL(1, crc32_calc_fake.call_count);
    TEST_ASSERT_EQUAL_PTR((void *)(uintptr_t)FLASH_STAGING_ADDR, crc32_calc_fake.arg0_val);
    TEST_ASSERT_EQUAL(2048, crc32_calc_fake.arg1_val);

    TEST_ASSERT_EQUAL(0, HAL_FLASH_Lock_fake.call_count);
    TEST_ASSERT_EQUAL(1, socket_tick_fake.call_count);
}

void GIVEN_VERIFY_STAGING_state_WHEN_crc_matches_AND_socket_not_connected_THEN_still_transitions_to_CPY_STAGING_TO_APP(void)
{
    // the server may close the connection after the last chunk; the copy does not need it
    init_verify_staging_state(2048, GOOD_CRC);
    crc32_calc_fake.return_val = GOOD_CRC;
    socket_is_connected_fake.return_val = false;

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_CPY_STAGING_TO_APP, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
}

void GIVEN_VERIFY_STAGING_state_WHEN_crc_mismatch_AND_retries_left_AND_connected_THEN_redownloads_from_scratch(void)
{
    for(uint8_t retries = 0; retries < 3; retries++) { // UPDATER_MAX_VERIFY_RETRIES
        RESET_FAKE(HAL_FLASH_Lock);
        init_verify_staging_state(2048, GOOD_CRC);
        updater.verify_retries = retries;
        crc32_calc_fake.return_val = BAD_CRC;
        socket_is_connected_fake.return_val = true;

        updater_tick(&updater);

        TEST_ASSERT_EQUAL(UPDATER_ERASE_STAGING, updater.state);
        TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
        TEST_ASSERT_EQUAL(retries + 1, updater.verify_retries);
        TEST_ASSERT_EQUAL(0, updater.fw_bytes_received);
        TEST_ASSERT_EQUAL(0, updater.fw_chunk_length);
        TEST_ASSERT_EQUAL(0, HAL_FLASH_Lock_fake.call_count);
    }
}

void GIVEN_VERIFY_STAGING_state_WHEN_crc_mismatch_AND_retries_exhausted_THEN_aborts_with_IMAGE_CORRUPTED(void)
{
    struct { bool connected; UpdaterState expected_state; } cases[] = {
        { false, UPDATER_ERROR },
        { true,  UPDATER_START_DISCONNECTING },
    };

    for(uint8_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        RESET_FAKE(HAL_FLASH_Lock);
        init_verify_staging_state(2048, GOOD_CRC);
        updater.verify_retries = 3;
        crc32_calc_fake.return_val = BAD_CRC;
        socket_is_connected_fake.return_val = cases[i].connected;

        updater_tick(&updater);

        TEST_ASSERT_EQUAL(cases[i].expected_state, updater.state);
        TEST_ASSERT_EQUAL(UPDATER_ERROR_IMAGE_CORRUPTED, updater.error);
        TEST_ASSERT_EQUAL(3, updater.verify_retries);
        TEST_ASSERT_EQUAL(1, HAL_FLASH_Lock_fake.call_count);
    }
}

void GIVEN_VERIFY_STAGING_state_WHEN_crc_mismatch_AND_socket_not_connected_THEN_aborts_without_retry(void)
{
    init_verify_staging_state(2048, GOOD_CRC);
    updater.verify_retries = 0; // retries are left, but there is nobody to download from
    crc32_calc_fake.return_val = BAD_CRC;
    socket_is_connected_fake.return_val = false;

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_ERROR, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_IMAGE_CORRUPTED, updater.error);
    TEST_ASSERT_EQUAL(0, updater.verify_retries);
}

void GIVEN_VERIFY_STAGING_state_WHEN_ticked_THEN_app_area_not_touched(void)
{
    init_verify_staging_state(2048, GOOD_CRC);
    crc32_calc_fake.return_val = GOOD_CRC;

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(0, HAL_FLASH_Unlock_fake.call_count);
    TEST_ASSERT_EQUAL(0, HAL_FLASHEx_Erase_fake.call_count);
    TEST_ASSERT_EQUAL(0, flash_write_fake.call_count);
    TEST_ASSERT_EQUAL(0, save_props_fake.call_count);
}

void GIVEN_CPY_STAGING_TO_APP_state_WHEN_everything_succeeds_THEN_app_replaced_AND_transitions_to_VERIFY_APP(void)
{
    init_copy_state(3000);

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_VERIFY_APP, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);

    // app is erased: sectors 4 and 5, never the staging sectors
    TEST_ASSERT_EQUAL(1, HAL_FLASHEx_Erase_fake.call_count);
    TEST_ASSERT_EQUAL(FLASH_TYPEERASE_SECTORS, captured_erase.TypeErase);
    TEST_ASSERT_EQUAL(FLASH_SECTOR_4, captured_erase.Sector);
    TEST_ASSERT_EQUAL(2, captured_erase.NbSectors);
    TEST_ASSERT_EQUAL(FLASH_VOLTAGE_RANGE_3, captured_erase.VoltageRange);

    // staging content is written to the app address, for the received size
    TEST_ASSERT_EQUAL(1, flash_write_fake.call_count);
    TEST_ASSERT_EQUAL_HEX32(FLASH_APP_ADDR, flash_write_fake.arg0_val);
    TEST_ASSERT_EQUAL_PTR((void *)(uintptr_t)FLASH_STAGING_ADDR, flash_write_fake.arg1_val);
    TEST_ASSERT_EQUAL(3000, flash_write_fake.arg2_val);

    TEST_ASSERT_EQUAL(1, HAL_FLASH_Unlock_fake.call_count);
    TEST_ASSERT_EQUAL(1, HAL_FLASH_Lock_fake.call_count);
    TEST_ASSERT_EQUAL(1, socket_tick_fake.call_count);
}

void GIVEN_CPY_STAGING_TO_APP_state_WHEN_app_is_valid_THEN_it_is_invalidated_before_anything_is_erased(void)
{
    init_copy_state(3000);
    updater.logger = NULL; // keep uart_write out of the call history
    FFF_RESET_HISTORY();

    updater_tick(&updater);

    // a power loss anywhere after save_props() leaves app_valid == 0 instead of a half-written "valid" app
    TEST_ASSERT_EQUAL(7, fff.call_history_idx);
    TEST_ASSERT_EQUAL_PTR((void *)get_props,          fff.call_history[0]);
    TEST_ASSERT_EQUAL_PTR((void *)save_props,         fff.call_history[1]);
    TEST_ASSERT_EQUAL_PTR((void *)HAL_FLASH_Unlock,   fff.call_history[2]);
    TEST_ASSERT_EQUAL_PTR((void *)HAL_FLASHEx_Erase,  fff.call_history[3]);
    TEST_ASSERT_EQUAL_PTR((void *)flash_write,        fff.call_history[4]);
    TEST_ASSERT_EQUAL_PTR((void *)HAL_FLASH_Lock,     fff.call_history[5]);
    TEST_ASSERT_EQUAL_PTR((void *)socket_tick,        fff.call_history[6]);

    TEST_ASSERT_EQUAL(1, save_props_fake.call_count);
    TEST_ASSERT_EQUAL(0, saved_props.app_valid);
}

void GIVEN_CPY_STAGING_TO_APP_state_WHEN_app_already_invalid_THEN_props_not_saved_again(void)
{
    init_copy_state(3000);
    set_props(true, 0, 0);

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(0, save_props_fake.call_count);
    TEST_ASSERT_EQUAL(UPDATER_VERIFY_APP, updater.state);
    TEST_ASSERT_EQUAL(1, HAL_FLASHEx_Erase_fake.call_count);
}

void GIVEN_CPY_STAGING_TO_APP_state_WHEN_received_size_differs_from_expected_THEN_aborts_with_LOGIC_AND_nothing_touched(void)
{
    uint32_t received[] = { 2999, 3001, 0 };

    for(uint8_t i = 0; i < sizeof(received) / sizeof(received[0]); i++) {
        RESET_FAKE(HAL_FLASH_Lock);
        RESET_FAKE(get_props);
        init_copy_state(3000);
        updater.fw_bytes_received = received[i];
        socket_is_connected_fake.return_val = false;

        updater_tick(&updater);

        TEST_ASSERT_EQUAL(UPDATER_ERROR, updater.state);
        TEST_ASSERT_EQUAL(UPDATER_ERROR_LOGIC, updater.error);
        TEST_ASSERT_EQUAL(0, get_props_fake.call_count);
        TEST_ASSERT_EQUAL(0, save_props_fake.call_count);
        TEST_ASSERT_EQUAL(0, HAL_FLASHEx_Erase_fake.call_count);
        TEST_ASSERT_EQUAL(0, flash_write_fake.call_count);
        TEST_ASSERT_EQUAL(1, HAL_FLASH_Lock_fake.call_count);
    }
}

void GIVEN_CPY_STAGING_TO_APP_state_WHEN_get_props_fails_THEN_aborts_with_FLASH_AND_nothing_erased(void)
{
    init_copy_state(3000);
    set_props(false, 0, 0);
    socket_is_connected_fake.return_val = false;

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_ERROR, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_FLASH, updater.error);
    TEST_ASSERT_EQUAL(0, save_props_fake.call_count);
    TEST_ASSERT_EQUAL(0, HAL_FLASH_Unlock_fake.call_count);
    TEST_ASSERT_EQUAL(0, HAL_FLASHEx_Erase_fake.call_count);
    TEST_ASSERT_EQUAL(1, HAL_FLASH_Lock_fake.call_count);
}

void GIVEN_CPY_STAGING_TO_APP_state_WHEN_invalidating_app_fails_THEN_aborts_with_FLASH_AND_app_not_erased(void)
{
    init_copy_state(3000);
    set_save_props(false);
    socket_is_connected_fake.return_val = false;

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_ERROR, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_FLASH, updater.error);
    TEST_ASSERT_EQUAL(1, save_props_fake.call_count);
    TEST_ASSERT_EQUAL(0, HAL_FLASH_Unlock_fake.call_count);
    TEST_ASSERT_EQUAL(0, HAL_FLASHEx_Erase_fake.call_count);
    TEST_ASSERT_EQUAL(0, flash_write_fake.call_count);
    TEST_ASSERT_EQUAL(1, HAL_FLASH_Lock_fake.call_count);
}

void GIVEN_CPY_STAGING_TO_APP_state_WHEN_flash_unlock_fails_THEN_aborts_with_FLASH_AND_app_not_erased(void)
{
    init_copy_state(3000);
    HAL_FLASH_Unlock_fake.return_val = HAL_ERROR;
    socket_is_connected_fake.return_val = false;

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_ERROR, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_FLASH, updater.error);
    TEST_ASSERT_EQUAL(0, HAL_FLASHEx_Erase_fake.call_count);
    TEST_ASSERT_EQUAL(0, flash_write_fake.call_count);
    TEST_ASSERT_EQUAL(1, HAL_FLASH_Lock_fake.call_count);
}

void GIVEN_CPY_STAGING_TO_APP_state_WHEN_erase_fails_THEN_aborts_with_APP_SECTOR_CORRUPTED_AND_nothing_written(void)
{
    init_copy_state(3000);
    erase_result = HAL_ERROR;
    socket_is_connected_fake.return_val = false;

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_ERROR, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_APP_SECTOR_CORRUPTED, updater.error);
    TEST_ASSERT_EQUAL(1, HAL_FLASHEx_Erase_fake.call_count);
    TEST_ASSERT_EQUAL(0, flash_write_fake.call_count);
    TEST_ASSERT_EQUAL(1, HAL_FLASH_Lock_fake.call_count);
}

void GIVEN_CPY_STAGING_TO_APP_state_WHEN_flash_write_fails_THEN_aborts_with_APP_SECTOR_CORRUPTED(void)
{
    struct { bool connected; UpdaterState expected_state; } cases[] = {
        { false, UPDATER_ERROR },
        { true,  UPDATER_START_DISCONNECTING },
    };

    for(uint8_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        RESET_FAKE(HAL_FLASH_Lock);
        init_copy_state(3000);
        flash_write_fake.return_val = false;
        socket_is_connected_fake.return_val = cases[i].connected;

        updater_tick(&updater);

        TEST_ASSERT_EQUAL(cases[i].expected_state, updater.state);
        TEST_ASSERT_EQUAL(UPDATER_ERROR_APP_SECTOR_CORRUPTED, updater.error);
        TEST_ASSERT_EQUAL(1, HAL_FLASH_Lock_fake.call_count); // locked once, by the abort
    }
}

void GIVEN_VERIFY_APP_state_WHEN_crc_matches_THEN_transitions_to_UPDATE_METADATA_AND_copy_retries_reset(void)
{
    init_verify_app_state(3000, GOOD_CRC);
    updater.copy_retries = 2;
    crc32_calc_fake.return_val = GOOD_CRC;

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_UPDATE_METADATA, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
    TEST_ASSERT_EQUAL(0, updater.copy_retries);

    // crc is computed over the app area, for the announced size only
    TEST_ASSERT_EQUAL(1, crc32_calc_fake.call_count);
    TEST_ASSERT_EQUAL_PTR((void *)(uintptr_t)FLASH_APP_ADDR, crc32_calc_fake.arg0_val);
    TEST_ASSERT_EQUAL(3000, crc32_calc_fake.arg1_val);

    TEST_ASSERT_EQUAL(0, HAL_FLASH_Lock_fake.call_count);
    TEST_ASSERT_EQUAL(1, socket_tick_fake.call_count);
}

void GIVEN_VERIFY_APP_state_WHEN_crc_mismatch_AND_retries_left_THEN_copies_again(void)
{
    for(uint8_t retries = 0; retries < 3; retries++) { // UPDATER_MAX_COPY_RETRIES
        RESET_FAKE(HAL_FLASH_Lock);
        init_verify_app_state(3000, GOOD_CRC);
        updater.copy_retries = retries;
        crc32_calc_fake.return_val = BAD_CRC;

        updater_tick(&updater);

        TEST_ASSERT_EQUAL(UPDATER_CPY_STAGING_TO_APP, updater.state);
        TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
        TEST_ASSERT_EQUAL(retries + 1, updater.copy_retries);
        TEST_ASSERT_EQUAL(0, HAL_FLASH_Lock_fake.call_count);
    }
}

void GIVEN_VERIFY_APP_state_WHEN_crc_mismatch_AND_socket_not_connected_THEN_still_copies_again(void)
{
    // the copy is local, so a closed connection does not matter here (unlike VERIFY_STAGING)
    init_verify_app_state(3000, GOOD_CRC);
    crc32_calc_fake.return_val = BAD_CRC;
    socket_is_connected_fake.return_val = false;

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_CPY_STAGING_TO_APP, updater.state);
    TEST_ASSERT_EQUAL(1, updater.copy_retries);
}

void GIVEN_VERIFY_APP_state_WHEN_crc_mismatch_AND_retries_exhausted_THEN_aborts_with_APP_SECTOR_CORRUPTED(void)
{
    struct { bool connected; UpdaterState expected_state; } cases[] = {
        { false, UPDATER_ERROR },
        { true,  UPDATER_START_DISCONNECTING },
    };

    for(uint8_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        RESET_FAKE(HAL_FLASH_Lock);
        init_verify_app_state(3000, GOOD_CRC);
        updater.copy_retries = 3;
        crc32_calc_fake.return_val = BAD_CRC;
        socket_is_connected_fake.return_val = cases[i].connected;

        updater_tick(&updater);

        TEST_ASSERT_EQUAL(cases[i].expected_state, updater.state);
        TEST_ASSERT_EQUAL(UPDATER_ERROR_APP_SECTOR_CORRUPTED, updater.error);
        TEST_ASSERT_EQUAL(3, updater.copy_retries);
        TEST_ASSERT_EQUAL(1, HAL_FLASH_Lock_fake.call_count);
    }
}

void GIVEN_VERIFY_APP_state_WHEN_ticked_THEN_metadata_not_touched(void)
{
    init_verify_app_state(3000, GOOD_CRC);
    crc32_calc_fake.return_val = GOOD_CRC;

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(0, get_props_fake.call_count);
    TEST_ASSERT_EQUAL(0, save_props_fake.call_count);
}

void GIVEN_UPDATE_METADATA_state_WHEN_props_saved_THEN_new_firmware_recorded_AND_transitions_to_START_DISCONNECTING(void)
{
    init_metadata_state(9, 3000, GOOD_CRC);

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_START_DISCONNECTING, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);

    TEST_ASSERT_EQUAL(1, save_props_fake.call_count);
    TEST_ASSERT_EQUAL(9, saved_props.fw_version);
    TEST_ASSERT_EQUAL(3000, saved_props.fw_length);
    TEST_ASSERT_EQUAL_HEX32(GOOD_CRC, saved_props.fw_crc);
    TEST_ASSERT_EQUAL(1, saved_props.app_valid);

    TEST_ASSERT_EQUAL(0, HAL_FLASH_Lock_fake.call_count); // not an abort
    TEST_ASSERT_EQUAL(1, socket_tick_fake.call_count);
}

void GIVEN_UPDATE_METADATA_state_WHEN_get_props_fails_THEN_aborts_with_FLASH_AND_nothing_saved(void)
{
    init_metadata_state(9, 3000, GOOD_CRC);
    set_props(false, 0, 0);
    socket_is_connected_fake.return_val = false;

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_ERROR, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_FLASH, updater.error);
    TEST_ASSERT_EQUAL(0, save_props_fake.call_count);
    TEST_ASSERT_EQUAL(1, HAL_FLASH_Lock_fake.call_count);
}

void GIVEN_UPDATE_METADATA_state_WHEN_save_props_fails_THEN_aborts_with_FLASH(void)
{
    struct { bool connected; UpdaterState expected_state; } cases[] = {
        { false, UPDATER_ERROR },
        { true,  UPDATER_START_DISCONNECTING },
    };

    for(uint8_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        RESET_FAKE(HAL_FLASH_Lock);
        RESET_FAKE(save_props);
        init_metadata_state(9, 3000, GOOD_CRC);
        set_save_props(false);
        socket_is_connected_fake.return_val = cases[i].connected;

        updater_tick(&updater);

        TEST_ASSERT_EQUAL(cases[i].expected_state, updater.state);
        TEST_ASSERT_EQUAL(UPDATER_ERROR_FLASH, updater.error);
        TEST_ASSERT_EQUAL(1, save_props_fake.call_count);
        TEST_ASSERT_EQUAL(1, HAL_FLASH_Lock_fake.call_count);
    }
}

void GIVEN_downloaded_image_WHEN_updater_ticked_through_verify_copy_and_metadata_THEN_reaches_START_DISCONNECTING(void)
{
    init_verify_staging_state(3000, GOOD_CRC);
    crc32_calc_fake.return_val = GOOD_CRC; // staging and app both match
    set_props(true, 1, 3);
    set_save_props(true);
    HAL_FLASH_Unlock_fake.return_val = HAL_OK;
    erase_result = HAL_OK;
    HAL_FLASHEx_Erase_fake.custom_fake = erase_capture;
    flash_write_fake.return_val = true;
    updater.fw_version_info.version = 4;
    socket_is_connected_fake.return_val = false; // server closed the connection after the last chunk

    updater_tick(&updater);
    TEST_ASSERT_EQUAL(UPDATER_CPY_STAGING_TO_APP, updater.state);
    updater_tick(&updater);
    TEST_ASSERT_EQUAL(UPDATER_VERIFY_APP, updater.state);
    updater_tick(&updater);
    TEST_ASSERT_EQUAL(UPDATER_UPDATE_METADATA, updater.state);
    updater_tick(&updater);
    TEST_ASSERT_EQUAL(UPDATER_START_DISCONNECTING, updater.state);

    TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
    TEST_ASSERT_EQUAL(1, flash_write_fake.call_count);
    TEST_ASSERT_EQUAL(1, HAL_FLASHEx_Erase_fake.call_count);
    TEST_ASSERT_EQUAL(1, saved_props.app_valid); // last save_props() call is the metadata update
    TEST_ASSERT_EQUAL(4, saved_props.fw_version);
    TEST_ASSERT_EQUAL(0, HAL_FLASH_Lock_fake.call_count - HAL_FLASH_Unlock_fake.call_count); // every unlock is paired with a lock
}

void GIVEN_app_crc_wrong_on_first_copy_WHEN_updater_ticked_THEN_copied_again_AND_succeeds(void)
{
    init_verify_staging_state(3000, GOOD_CRC);
    uint32_t crcs[] = { GOOD_CRC, BAD_CRC, GOOD_CRC }; // staging ok, first app copy bad, second app copy ok
    SET_RETURN_SEQ(crc32_calc, crcs, 3);
    set_props(true, 1, 3);
    set_save_props(true);
    HAL_FLASH_Unlock_fake.return_val = HAL_OK;
    erase_result = HAL_OK;
    HAL_FLASHEx_Erase_fake.custom_fake = erase_capture;
    flash_write_fake.return_val = true;

    updater_tick(&updater);                                   // VERIFY_STAGING -> CPY
    updater_tick(&updater);                                   // CPY -> VERIFY_APP
    updater_tick(&updater);                                   // bad crc
    TEST_ASSERT_EQUAL(UPDATER_CPY_STAGING_TO_APP, updater.state);
    TEST_ASSERT_EQUAL(1, updater.copy_retries);
    updater_tick(&updater);                                   // CPY again
    TEST_ASSERT_EQUAL(UPDATER_VERIFY_APP, updater.state);
    updater_tick(&updater);                                   // good crc

    TEST_ASSERT_EQUAL(UPDATER_UPDATE_METADATA, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
    TEST_ASSERT_EQUAL(0, updater.copy_retries);
    TEST_ASSERT_EQUAL(2, flash_write_fake.call_count);
    TEST_ASSERT_EQUAL(2, HAL_FLASHEx_Erase_fake.call_count);
}

void GIVEN_staging_crc_wrong_WHEN_connected_THEN_staging_erased_AND_download_restarts(void)
{
    init_verify_staging_state(3000, GOOD_CRC);
    crc32_calc_fake.return_val = BAD_CRC;
    socket_is_connected_fake.return_val = true;
    HAL_FLASH_Unlock_fake.return_val = HAL_OK;
    erase_result = HAL_OK;
    HAL_FLASHEx_Erase_fake.custom_fake = erase_capture;

    updater_tick(&updater);
    TEST_ASSERT_EQUAL(UPDATER_ERASE_STAGING, updater.state);

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_START_SEND_GET_FW_CHUNK, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
    TEST_ASSERT_EQUAL(0, updater.fw_bytes_received);
    TEST_ASSERT_EQUAL(FLASH_SECTOR_6, captured_erase.Sector); // staging, not app
    TEST_ASSERT_EQUAL(1, updater.verify_retries);
}

void GIVEN_START_DISCONNECTING_state_WHEN_not_connected_AND_no_error_THEN_transitions_to_FINISHED(void)
{
    init_updater(UPDATER_START_DISCONNECTING);
    socket_is_connected_fake.return_val = false;

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_FINISHED, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
    TEST_ASSERT_EQUAL(0, socket_disconnect_fake.call_count);
    TEST_ASSERT_EQUAL(0, HAL_FLASH_Lock_fake.call_count);
    TEST_ASSERT_EQUAL(1, socket_tick_fake.call_count);

    const char *msg = (const char *)uart_write_fake.arg1_val;
    TEST_ASSERT_NOT_NULL(strstr(msg, "is_success=true"));
}

void GIVEN_START_DISCONNECTING_state_WHEN_not_connected_AND_error_set_THEN_transitions_to_ERROR_AND_keeps_error(void)
{
    init_updater(UPDATER_START_DISCONNECTING);
    updater.error = UPDATER_ERROR_IMAGE_CORRUPTED;
    socket_is_connected_fake.return_val = false;

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_ERROR, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_IMAGE_CORRUPTED, updater.error);
    TEST_ASSERT_EQUAL(0, socket_disconnect_fake.call_count);

    const char *msg = (const char *)uart_write_fake.arg1_val;
    TEST_ASSERT_NOT_NULL(strstr(msg, "is_success=false"));
}

void GIVEN_START_DISCONNECTING_state_WHEN_connected_AND_task_started_THEN_transitions_to_DISCONNECTING(void)
{
    init_updater(UPDATER_START_DISCONNECTING);
    updater.error = UPDATER_ERROR_NETWORK; // failed update that is still closing the connection
    socket_is_connected_fake.return_val = true;
    socket_disconnect_fake.return_val = SOCKET_TASK_STARTED;

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_DISCONNECTING, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NETWORK, updater.error);
    TEST_ASSERT_EQUAL(1, socket_disconnect_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(&client, socket_disconnect_fake.arg0_val);
    TEST_ASSERT_EQUAL(0, HAL_FLASH_Lock_fake.call_count);
    TEST_ASSERT_EQUAL(1, socket_tick_fake.call_count);
}

void GIVEN_START_DISCONNECTING_state_WHEN_connected_AND_task_busy_THEN_state_stays_the_same(void)
{
    init_updater(UPDATER_START_DISCONNECTING);
    socket_is_connected_fake.return_val = true;
    socket_disconnect_fake.return_val = SOCKET_TASK_BUSY;

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_START_DISCONNECTING, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
    TEST_ASSERT_EQUAL(1, socket_disconnect_fake.call_count);
}

void GIVEN_START_DISCONNECTING_state_WHEN_task_rejected_AND_no_error_THEN_transitions_to_ERROR_with_LOGIC(void)
{
    init_updater(UPDATER_START_DISCONNECTING);
    socket_is_connected_fake.return_val = true;
    socket_disconnect_fake.return_val = SOCKET_TASK_REJECTED;

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_ERROR, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_LOGIC, updater.error);
    TEST_ASSERT_EQUAL(0, HAL_FLASH_Lock_fake.call_count); // not routed through updater_abort

    const char *msg = (const char *)uart_write_fake.arg1_val;
    TEST_ASSERT_NOT_NULL(strstr(msg, "Disconnect task rejected"));
}

void GIVEN_START_DISCONNECTING_state_WHEN_task_rejected_AND_error_already_set_THEN_original_error_kept(void)
{
    init_updater(UPDATER_START_DISCONNECTING);
    updater.error = UPDATER_ERROR_FLASH;
    socket_is_connected_fake.return_val = true;
    socket_disconnect_fake.return_val = SOCKET_TASK_REJECTED;

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_ERROR, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_FLASH, updater.error);
}

void GIVEN_DISCONNECTING_state_WHEN_ticked_THEN_disconnect_not_requested_again(void)
{
    init_updater(UPDATER_DISCONNECTING);
    socket_is_connected_fake.return_val = true;

    updater_tick(&updater);
    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_DISCONNECTING, updater.state);
    TEST_ASSERT_EQUAL(0, socket_disconnect_fake.call_count);
    TEST_ASSERT_EQUAL(2, socket_tick_fake.call_count);
}

void GIVEN_disconnect_started_WHEN_connection_callback_reports_disconnected_THEN_FINISHED(void)
{
    init_updater(UPDATER_START_DISCONNECTING);
    socket_is_connected_fake.return_val = true;
    socket_disconnect_fake.return_val = SOCKET_TASK_STARTED;

    updater_tick(&updater);
    TEST_ASSERT_EQUAL(UPDATER_DISCONNECTING, updater.state);

    notify_connection(false);

    TEST_ASSERT_EQUAL(UPDATER_FINISHED, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
}

void GIVEN_abort_WHEN_socket_connected_THEN_log_reports_is_connected_true(void)
{
    init_verify_state(0, 5);
    socket_is_connected_fake.return_val = true;

    updater_tick(&updater);

    const char *msg = (const char *)uart_write_fake.arg1_val;
    TEST_ASSERT_NOT_NULL(strstr(msg, "UPDATER_ERROR_IMAGE_0_SIZE"));
    TEST_ASSERT_NOT_NULL(strstr(msg, "UPDATER_VERIFY_FW_VERSION"));
    TEST_ASSERT_NOT_NULL(strstr(msg, "is_connected=true"));
}

void GIVEN_abort_in_wait_state_WHEN_timeout_THEN_log_names_the_error_and_the_state(void)
{
    init_updater(UPDATER_WAIT_FOR_FW_CHUNK);
    updater.request_send_timestamp = 1000;
    HAL_GetTick_fake.return_val = 20000;

    updater_tick(&updater);

    const char *msg = (const char *)uart_write_fake.arg1_val;
    TEST_ASSERT_NOT_NULL(strstr(msg, "UPDATER_ERROR_RESPONSE_TIMEOUT"));
    TEST_ASSERT_NOT_NULL(strstr(msg, "UPDATER_WAIT_FOR_FW_CHUNK"));
}

void GIVEN_abort_WHEN_error_already_set_THEN_error_is_overwritten_by_the_latest(void)
{
    init_verify_state(0, 5);
    updater.error = UPDATER_ERROR_NETWORK;
    socket_is_connected_fake.return_val = false;

    updater_tick(&updater);

    TEST_ASSERT_EQUAL(UPDATER_ERROR, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_IMAGE_0_SIZE, updater.error);
}

void GIVEN_abort_WHEN_state_is_not_a_known_state_THEN_log_uses_UPDATER_UNKNOWN(void)
{
    init_updater((UpdaterState)200);
    socket_is_connected_fake.return_val = false;

    notify_connection(false); // not idle/error/finished, so it aborts

    TEST_ASSERT_EQUAL(UPDATER_ERROR, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NETWORK, updater.error);

    const char *msg = (const char *)uart_write_fake.arg1_val;
    TEST_ASSERT_NOT_NULL(strstr(msg, "UPDATER_UNKNOWN"));
}

void GIVEN_idle_updater_WHEN_update_started_AND_server_has_newer_firmware_THEN_ticked_through_to_FINISHED(void)
{
    uint8_t payload[] = { 0x01 };
    SendCallback cb;

    // device state: valid app, older version
    set_props(true, 1, 3);
    set_save_props(true);
    HAL_FLASH_Unlock_fake.return_val = HAL_OK;
    erase_result = HAL_OK;
    HAL_FLASHEx_Erase_fake.custom_fake = erase_capture;
    flash_write_fake.return_val = true;
    crc32_calc_fake.return_val = 0xDEADBEEFu; // matches parse_version_ok's crc, for staging and app
    parse_fw_version_info_fake.custom_fake = parse_version_ok; // version 7, 2048 bytes

    init_updater(UPDATER_IDLE);
    updater_start_update(&updater);
    TEST_ASSERT_EQUAL(UPDATER_START_CONNECTING, updater.state);

    // connect
    socket_connect_fake.return_val = SOCKET_TASK_STARTED;
    updater_tick(&updater);
    TEST_ASSERT_EQUAL(UPDATER_CONNECTING, updater.state);
    notify_connection(true);
    TEST_ASSERT_EQUAL(UPDATER_START_SEND_GET_FW_VERSION, updater.state);

    // version request and response
    get_version_request_fake.return_val = 10;
    socket_send_fake.return_val = SOCKET_TASK_STARTED;
    updater_tick(&updater);
    cb = socket_send_fake.arg3_val;
    cb(SOCKET_STATUS_OK, &updater);
    TEST_ASSERT_EQUAL(UPDATER_WAIT_FOR_FW_VERSION_RESPONSE, updater.state);
    notify_data(SOCKET_STATUS_OK, payload, sizeof(payload));
    TEST_ASSERT_EQUAL(UPDATER_VERIFY_FW_VERSION, updater.state);

    // verify version, erase staging
    updater_tick(&updater);
    TEST_ASSERT_EQUAL(UPDATER_ERASE_STAGING, updater.state);
    updater_tick(&updater);
    TEST_ASSERT_EQUAL(UPDATER_START_SEND_GET_FW_CHUNK, updater.state);

    // two chunks of 1024 bytes
    get_fw_chunk_request_fake.return_val = 12;
    for(uint8_t i = 0; i < 2; i++) {
        updater_tick(&updater);
        TEST_ASSERT_EQUAL(UPDATER_SENDING_GET_FW_CHUNK, updater.state);
        cb = socket_send_fake.arg3_val;
        cb(SOCKET_STATUS_OK, &updater);
        set_chunk_response(true, 1024);
        notify_data(SOCKET_STATUS_OK, payload, sizeof(payload));
        TEST_ASSERT_EQUAL(UPDATER_SAVE_CHUNK, updater.state);
        updater_tick(&updater);
    }
    TEST_ASSERT_EQUAL(UPDATER_VERIFY_STAGING, updater.state);
    TEST_ASSERT_EQUAL(2048, updater.fw_bytes_received);

    // verify staging, copy, verify app, metadata
    updater_tick(&updater);
    TEST_ASSERT_EQUAL(UPDATER_CPY_STAGING_TO_APP, updater.state);
    updater_tick(&updater);
    TEST_ASSERT_EQUAL(UPDATER_VERIFY_APP, updater.state);
    updater_tick(&updater);
    TEST_ASSERT_EQUAL(UPDATER_UPDATE_METADATA, updater.state);
    updater_tick(&updater);
    TEST_ASSERT_EQUAL(UPDATER_START_DISCONNECTING, updater.state);

    // disconnect
    socket_is_connected_fake.return_val = true;
    socket_disconnect_fake.return_val = SOCKET_TASK_STARTED;
    updater_tick(&updater);
    TEST_ASSERT_EQUAL(UPDATER_DISCONNECTING, updater.state);
    notify_connection(false);

    TEST_ASSERT_EQUAL(UPDATER_FINISHED, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);

    // new firmware recorded
    TEST_ASSERT_EQUAL(7, saved_props.fw_version);
    TEST_ASSERT_EQUAL(2048, saved_props.fw_length);
    TEST_ASSERT_EQUAL_HEX32(0xDEADBEEFu, saved_props.fw_crc);
    TEST_ASSERT_EQUAL(1, saved_props.app_valid);

    // flash is never left unlocked, and nothing aborted
    TEST_ASSERT_EQUAL(HAL_FLASH_Unlock_fake.call_count, HAL_FLASH_Lock_fake.call_count);
}

void GIVEN_idle_updater_WHEN_server_has_same_firmware_THEN_ends_in_FINISHED_without_touching_flash(void)
{
    uint8_t payload[] = { 0x01 };

    set_props(true, 1, 7); // same version as parse_version_ok reports
    parse_fw_version_info_fake.custom_fake = parse_version_ok;

    init_updater(UPDATER_IDLE);
    updater_start_update(&updater);

    socket_connect_fake.return_val = SOCKET_TASK_STARTED;
    updater_tick(&updater);
    notify_connection(true);

    get_version_request_fake.return_val = 10;
    socket_send_fake.return_val = SOCKET_TASK_STARTED;
    updater_tick(&updater);
    SendCallback cb = socket_send_fake.arg3_val;
    cb(SOCKET_STATUS_OK, &updater);
    notify_data(SOCKET_STATUS_OK, payload, sizeof(payload));

    updater_tick(&updater); // VERIFY_FW_VERSION: no update needed
    TEST_ASSERT_EQUAL(UPDATER_START_DISCONNECTING, updater.state);

    socket_is_connected_fake.return_val = true;
    socket_disconnect_fake.return_val = SOCKET_TASK_STARTED;
    updater_tick(&updater);
    notify_connection(false);

    TEST_ASSERT_EQUAL(UPDATER_FINISHED, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
    TEST_ASSERT_EQUAL(0, HAL_FLASH_Unlock_fake.call_count);
    TEST_ASSERT_EQUAL(0, HAL_FLASHEx_Erase_fake.call_count);
    TEST_ASSERT_EQUAL(0, flash_write_fake.call_count);
    TEST_ASSERT_EQUAL(0, save_props_fake.call_count);
}

void GIVEN_update_failed_while_connected_WHEN_disconnect_completes_THEN_ends_in_ERROR_AND_can_be_restarted(void)
{
    // server announces an empty image, the updater aborts and closes the connection
    init_verify_state(0, 5);
    socket_is_connected_fake.return_val = true;
    socket_disconnect_fake.return_val = SOCKET_TASK_STARTED;

    updater_tick(&updater);
    TEST_ASSERT_EQUAL(UPDATER_START_DISCONNECTING, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_IMAGE_0_SIZE, updater.error);

    updater_tick(&updater);
    TEST_ASSERT_EQUAL(UPDATER_DISCONNECTING, updater.state);

    notify_connection(false);
    TEST_ASSERT_EQUAL(UPDATER_ERROR, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_IMAGE_0_SIZE, updater.error);

    // a new attempt starts from scratch
    updater_start_update(&updater);
    TEST_ASSERT_EQUAL(UPDATER_START_CONNECTING, updater.state);
    TEST_ASSERT_EQUAL(UPDATER_ERROR_NONE, updater.error);
}

int main(void)
{
    UNITY_BEGIN();

    printf("[updater_init()]-------------------------------------\n");
    RUN_TEST(GIVEN_NULL_pointers_WHEN_updater_init_called_THEN_returns_false);
    RUN_TEST(GIVEN_valid_arguments_WHEN_updater_init_called_THEN_returns_true_AND_fields_are_initialized);
    printf("\n");

    printf("[START_CONNECTING]-----------------------------------\n");
    RUN_TEST(GIVEN_UPDATER_START_CONNECTING_state_WHEN_updater_tick_called_AND_task_started_THEN_transitions_to_CONNECTING);
    RUN_TEST(GIVEN_UPDATER_START_CONNECTING_state_WHEN_updater_tick_called_AND_task_busy_THEN_state_stays_the_same);
    RUN_TEST(GIVEN_UPDATER_START_CONNECTING_state_WHEN_updater_tick_called_AND_task_rejected_AND_not_connected_THEN_aborts_to_ERROR_with_LOGIC);
    RUN_TEST(GIVEN_UPDATER_START_CONNECTING_state_WHEN_updater_tick_called_AND_task_rejected_AND_connected_THEN_aborts_to_START_DISCONNECTING);
    RUN_TEST(GIVEN_UPDATER_START_CONNECTING_state_WHEN_task_rejected_THEN_logs_to_logger);
    RUN_TEST(GIVEN_UPDATER_START_CONNECTING_state_WHEN_task_started_or_busy_THEN_flash_not_locked_AND_no_error);
    RUN_TEST(GIVEN_NULL_logger_WHEN_task_rejected_THEN_nothing_written_AND_no_crash);
    RUN_TEST(GIVEN_task_rejected_WHEN_abort_logs_THEN_message_contains_error_state_and_connection);
    printf("\n");

    printf("[updater_start_update()]-------------------------------\n");
    RUN_TEST(GIVEN_NULL_pointer_WHEN_updater_start_update_called_THEN_returns_safely);
    RUN_TEST(GIVEN_startable_state_WHEN_updater_start_update_called_THEN_state_set_AND_counters_cleared);
    RUN_TEST(GIVEN_update_in_progress_WHEN_updater_start_update_called_THEN_ignored);
    RUN_TEST(GIVEN_any_non_startable_state_WHEN_updater_start_update_called_THEN_ignored);
    printf("\n");

    printf("[updater_tick()]---------------------------------------\n");
    RUN_TEST(GIVEN_NULL_pointer_WHEN_updater_tick_called_THEN_returns_safely);
    RUN_TEST(GIVEN_out_of_range_state_WHEN_updater_tick_called_THEN_nothing_happens);
    RUN_TEST(GIVEN_waiting_states_WHEN_updater_tick_called_THEN_only_socket_ticked_AND_state_unchanged);
    RUN_TEST(GIVEN_state_far_beyond_range_WHEN_updater_tick_called_THEN_nothing_happens);
    printf("\n");

    printf("[on_connection_status_change()]----------------------\n");
    printf("Connected\n");
    RUN_TEST(GIVEN_UPDATER_CONNECTING_state_WHEN_connected_THEN_transitions_to_START_SEND_GET_FW_VERSION);
    RUN_TEST(GIVEN_state_other_than_CONNECTING_WHEN_connected_THEN_nothing_changes);
    RUN_TEST(GIVEN_NULL_context_WHEN_connection_callback_invoked_THEN_nothing_happens);

    printf("Disconnected on purpose\n");
    RUN_TEST(GIVEN_disconnecting_states_AND_no_error_WHEN_disconnected_THEN_transitions_to_FINISHED);
    RUN_TEST(GIVEN_disconnecting_states_AND_error_set_WHEN_disconnected_THEN_transitions_to_ERROR_AND_keeps_error);

    printf("Disconnected after download complete\n");
    RUN_TEST(GIVEN_download_complete_states_WHEN_disconnected_THEN_state_unchanged_AND_no_abort);
    RUN_TEST(GIVEN_SAVE_CHUNK_state_AND_last_chunk_WHEN_disconnected_THEN_state_unchanged_AND_no_abort);

    printf("Disconnected mid-download\n");
    RUN_TEST(GIVEN_SAVE_CHUNK_state_AND_not_last_chunk_WHEN_disconnected_THEN_aborts_with_NETWORK);
    RUN_TEST(GIVEN_download_in_progress_states_WHEN_disconnected_THEN_aborts_to_ERROR_with_NETWORK);
    RUN_TEST(GIVEN_connection_lost_during_connecting_WHEN_disconnected_THEN_aborts_with_NETWORK);
    RUN_TEST(GIVEN_abort_on_disconnect_WHEN_socket_still_reports_connected_THEN_goes_to_START_DISCONNECTING);

    printf("Disconnected while not updating\n");
    RUN_TEST(GIVEN_idle_error_finished_states_WHEN_disconnected_THEN_nothing_happens);
    printf("\n");

    printf("[GET_FW_VERSION]---------------------------------------\n");
    printf("Sending request\n");
    RUN_TEST(GIVEN_START_SEND_GET_FW_VERSION_state_WHEN_task_started_THEN_transitions_to_SENDING_AND_stores_timestamp);
    RUN_TEST(GIVEN_START_SEND_GET_FW_VERSION_state_WHEN_task_busy_THEN_state_stays_the_same_AND_timestamp_untouched);
    RUN_TEST(GIVEN_START_SEND_GET_FW_VERSION_state_WHEN_task_rejected_THEN_aborts_with_LOGIC);
    RUN_TEST(GIVEN_START_SEND_GET_FW_VERSION_state_WHEN_request_length_is_0_THEN_aborts_with_LOGIC_AND_nothing_sent);

    printf("Send callback\n");
    RUN_TEST(GIVEN_SENDING_GET_FW_VERSION_state_WHEN_send_callback_OK_THEN_transitions_to_WAIT_FOR_FW_VERSION_RESPONSE);
    RUN_TEST(GIVEN_SENDING_GET_FW_VERSION_state_WHEN_send_callback_fails_AND_retries_left_THEN_retries_incremented_AND_resend_scheduled);
    RUN_TEST(GIVEN_SENDING_GET_FW_VERSION_state_WHEN_send_callback_fails_AND_retries_exhausted_THEN_aborts_with_NETWORK);
    RUN_TEST(GIVEN_state_other_than_SENDING_GET_FW_VERSION_WHEN_send_callback_invoked_THEN_ignored);
    RUN_TEST(GIVEN_NULL_context_WHEN_send_callback_invoked_THEN_nothing_happens);
    RUN_TEST(GIVEN_send_failed_WHEN_updater_ticked_again_THEN_request_is_sent_again);

    printf("Response\n");
    RUN_TEST(GIVEN_WAIT_FOR_FW_VERSION_RESPONSE_state_WHEN_valid_response_received_THEN_info_stored_AND_transitions_to_VERIFY_FW_VERSION);
    RUN_TEST(GIVEN_WAIT_FOR_FW_VERSION_RESPONSE_state_WHEN_response_unparseable_THEN_aborts_with_NETWORK);
    RUN_TEST(GIVEN_WAIT_FOR_FW_VERSION_RESPONSE_state_WHEN_error_status_AND_retries_left_THEN_retries_incremented_AND_request_resent);
    RUN_TEST(GIVEN_WAIT_FOR_FW_VERSION_RESPONSE_state_WHEN_error_status_AND_retries_exhausted_THEN_aborts_with_NETWORK);
    RUN_TEST(GIVEN_WAIT_FOR_FW_VERSION_RESPONSE_state_WHEN_OK_response_AND_retries_at_max_THEN_still_processed);
    RUN_TEST(GIVEN_state_not_waiting_for_a_response_WHEN_data_received_THEN_aborts_with_NETWORK);
    RUN_TEST(GIVEN_NULL_context_WHEN_data_callback_invoked_THEN_nothing_happens);
    RUN_TEST(GIVEN_updater_in_START_SEND_GET_FW_VERSION_WHEN_request_acknowledged_AND_response_received_THEN_reaches_VERIFY_FW_VERSION);

    printf("Response timeout (version and chunk)\n");
    RUN_TEST(GIVEN_waiting_for_response_WHEN_time_not_elapsed_THEN_state_stays_the_same);
    RUN_TEST(GIVEN_waiting_for_response_WHEN_exactly_10000ms_elapsed_THEN_still_waiting);
    RUN_TEST(GIVEN_waiting_for_response_WHEN_timeout_exceeded_THEN_aborts_with_RESPONSE_TIMEOUT);
    RUN_TEST(GIVEN_waiting_for_response_WHEN_tick_counter_wraps_around_THEN_timeout_computed_correctly);
    printf("\n");

    printf("[VERIFY_FW_VERSION]-----------------------------------\n");
    printf("Image size checks\n");
    RUN_TEST(GIVEN_VERIFY_FW_VERSION_state_WHEN_total_size_is_0_THEN_aborts_with_IMAGE_0_SIZE);
    RUN_TEST(GIVEN_VERIFY_FW_VERSION_state_WHEN_total_size_exceeds_app_area_THEN_aborts_with_IMAGE_TOO_LARGE);
    RUN_TEST(GIVEN_VERIFY_FW_VERSION_state_WHEN_total_size_is_exactly_app_area_THEN_accepted);
    RUN_TEST(GIVEN_VERIFY_FW_VERSION_state_WHEN_total_size_is_1_THEN_accepted);
    RUN_TEST(GIVEN_VERIFY_FW_VERSION_state_WHEN_size_invalid_AND_socket_connected_THEN_goes_to_START_DISCONNECTING);

    printf("Props and update decision\n");
    RUN_TEST(GIVEN_VERIFY_FW_VERSION_state_WHEN_get_props_fails_THEN_aborts_with_FLASH);
    RUN_TEST(GIVEN_VERIFY_FW_VERSION_state_WHEN_update_needed_THEN_transitions_to_ERASE_STAGING);
    RUN_TEST(GIVEN_VERIFY_FW_VERSION_state_WHEN_update_not_needed_THEN_transitions_to_START_DISCONNECTING_without_error);
    RUN_TEST(GIVEN_VERIFY_FW_VERSION_state_WHEN_update_not_needed_THEN_flash_not_touched);
    printf("\n");

    printf("[ERASE_STAGING]---------------------------------------\n");
    RUN_TEST(GIVEN_ERASE_STAGING_state_WHEN_flash_unlock_fails_THEN_aborts_with_FLASH_AND_nothing_erased);
    RUN_TEST(GIVEN_ERASE_STAGING_state_WHEN_erase_fails_THEN_aborts_with_FLASH_AND_flash_locked);
    RUN_TEST(GIVEN_ERASE_STAGING_state_WHEN_flash_fails_AND_socket_connected_THEN_goes_to_START_DISCONNECTING);
    RUN_TEST(GIVEN_ERASE_STAGING_state_WHEN_erase_succeeds_THEN_erases_staging_sectors_AND_locks_flash_AND_transitions_to_START_SEND_GET_FW_CHUNK);
    RUN_TEST(GIVEN_VERIFY_FW_VERSION_state_WHEN_update_needed_THEN_two_ticks_reach_START_SEND_GET_FW_CHUNK);
    RUN_TEST(GIVEN_ERASE_STAGING_state_WHEN_ticked_THEN_socket_ticked_once);
    printf("\n");

    printf("[GET_FW_CHUNK]-----------------------------------------\n");
    printf("Sending request\n");
    RUN_TEST(GIVEN_START_SEND_GET_FW_CHUNK_state_WHEN_task_started_THEN_transitions_to_SENDING_AND_stores_timestamp);
    RUN_TEST(GIVEN_START_SEND_GET_FW_CHUNK_state_WHEN_ticked_THEN_requested_chunk_size_is_clamped_to_remaining_bytes);
    RUN_TEST(GIVEN_START_SEND_GET_FW_CHUNK_state_WHEN_task_busy_THEN_state_stays_the_same_AND_timestamp_untouched);
    RUN_TEST(GIVEN_START_SEND_GET_FW_CHUNK_state_WHEN_task_rejected_THEN_aborts_with_LOGIC);
    RUN_TEST(GIVEN_START_SEND_GET_FW_CHUNK_state_WHEN_request_length_is_0_THEN_aborts_with_LOGIC_AND_nothing_sent);

    printf("Send callback\n");
    RUN_TEST(GIVEN_SENDING_GET_FW_CHUNK_state_WHEN_send_callback_OK_THEN_transitions_to_WAIT_FOR_FW_CHUNK);
    RUN_TEST(GIVEN_SENDING_GET_FW_CHUNK_state_WHEN_send_callback_fails_AND_retries_left_THEN_retries_incremented_AND_resend_scheduled);
    RUN_TEST(GIVEN_SENDING_GET_FW_CHUNK_state_WHEN_send_callback_fails_AND_retries_exhausted_THEN_aborts_with_NETWORK);
    RUN_TEST(GIVEN_state_other_than_SENDING_GET_FW_CHUNK_WHEN_chunk_send_callback_invoked_THEN_ignored);
    RUN_TEST(GIVEN_NULL_context_WHEN_chunk_send_callback_invoked_THEN_nothing_happens);
    RUN_TEST(GIVEN_chunk_send_failed_WHEN_updater_ticked_again_THEN_request_is_sent_again);

    printf("Response\n");
    RUN_TEST(GIVEN_WAIT_FOR_FW_CHUNK_state_WHEN_valid_chunk_received_THEN_transitions_to_SAVE_CHUNK_AND_retries_reset);
    RUN_TEST(GIVEN_WAIT_FOR_FW_CHUNK_state_WHEN_chunk_completes_the_image_exactly_THEN_accepted);
    RUN_TEST(GIVEN_WAIT_FOR_FW_CHUNK_state_WHEN_chunk_received_THEN_progress_is_logged);
    RUN_TEST(GIVEN_WAIT_FOR_FW_CHUNK_state_WHEN_chunk_unparseable_THEN_aborts_with_NETWORK);
    RUN_TEST(GIVEN_WAIT_FOR_FW_CHUNK_state_WHEN_chunk_length_is_0_THEN_aborts_with_NETWORK);
    RUN_TEST(GIVEN_WAIT_FOR_FW_CHUNK_state_WHEN_chunk_exceeds_total_size_THEN_aborts_with_NETWORK);
    RUN_TEST(GIVEN_WAIT_FOR_FW_CHUNK_state_WHEN_error_status_AND_retries_left_THEN_retries_incremented_AND_request_resent);
    RUN_TEST(GIVEN_WAIT_FOR_FW_CHUNK_state_WHEN_error_status_AND_retries_exhausted_THEN_aborts_with_NETWORK);
    RUN_TEST(GIVEN_WAIT_FOR_FW_CHUNK_state_WHEN_OK_chunk_AND_retries_at_max_THEN_still_processed);
    printf("\n");

    printf("[SAVE_CHUNK]-------------------------------------------\n");
    RUN_TEST(GIVEN_SAVE_CHUNK_state_WHEN_more_bytes_expected_THEN_chunk_written_AND_transitions_to_START_SEND_GET_FW_CHUNK);
    RUN_TEST(GIVEN_SAVE_CHUNK_state_WHEN_chunk_is_not_the_first_THEN_written_at_staging_address_plus_offset);
    RUN_TEST(GIVEN_SAVE_CHUNK_state_WHEN_last_chunk_saved_THEN_transitions_to_VERIFY_STAGING);
    RUN_TEST(GIVEN_SAVE_CHUNK_state_WHEN_flash_unlock_fails_THEN_aborts_with_FLASH_AND_nothing_written);
    RUN_TEST(GIVEN_SAVE_CHUNK_state_WHEN_flash_write_fails_THEN_aborts_with_FLASH_AND_progress_not_advanced);

    printf("Full chunk loop\n");
    RUN_TEST(GIVEN_image_of_two_chunks_WHEN_updater_ticked_through_the_download_THEN_reaches_VERIFY_STAGING);
    printf("\n");

    printf("[VERIFY_STAGING]---------------------------------------\n");
    RUN_TEST(GIVEN_VERIFY_STAGING_state_WHEN_crc_matches_THEN_transitions_to_CPY_STAGING_TO_APP_AND_verify_retries_reset);
    RUN_TEST(GIVEN_VERIFY_STAGING_state_WHEN_crc_matches_AND_socket_not_connected_THEN_still_transitions_to_CPY_STAGING_TO_APP);
    RUN_TEST(GIVEN_VERIFY_STAGING_state_WHEN_crc_mismatch_AND_retries_left_AND_connected_THEN_redownloads_from_scratch);
    RUN_TEST(GIVEN_VERIFY_STAGING_state_WHEN_crc_mismatch_AND_retries_exhausted_THEN_aborts_with_IMAGE_CORRUPTED);
    RUN_TEST(GIVEN_VERIFY_STAGING_state_WHEN_crc_mismatch_AND_socket_not_connected_THEN_aborts_without_retry);
    RUN_TEST(GIVEN_VERIFY_STAGING_state_WHEN_ticked_THEN_app_area_not_touched);
    printf("\n");

    printf("[CPY_STAGING_TO_APP]-----------------------------------\n");
    printf("Successful copy\n");
    RUN_TEST(GIVEN_CPY_STAGING_TO_APP_state_WHEN_everything_succeeds_THEN_app_replaced_AND_transitions_to_VERIFY_APP);
    RUN_TEST(GIVEN_CPY_STAGING_TO_APP_state_WHEN_app_is_valid_THEN_it_is_invalidated_before_anything_is_erased);
    RUN_TEST(GIVEN_CPY_STAGING_TO_APP_state_WHEN_app_already_invalid_THEN_props_not_saved_again);

    printf("Failures\n");
    RUN_TEST(GIVEN_CPY_STAGING_TO_APP_state_WHEN_received_size_differs_from_expected_THEN_aborts_with_LOGIC_AND_nothing_touched);
    RUN_TEST(GIVEN_CPY_STAGING_TO_APP_state_WHEN_get_props_fails_THEN_aborts_with_FLASH_AND_nothing_erased);
    RUN_TEST(GIVEN_CPY_STAGING_TO_APP_state_WHEN_invalidating_app_fails_THEN_aborts_with_FLASH_AND_app_not_erased);
    RUN_TEST(GIVEN_CPY_STAGING_TO_APP_state_WHEN_flash_unlock_fails_THEN_aborts_with_FLASH_AND_app_not_erased);
    RUN_TEST(GIVEN_CPY_STAGING_TO_APP_state_WHEN_erase_fails_THEN_aborts_with_APP_SECTOR_CORRUPTED_AND_nothing_written);
    RUN_TEST(GIVEN_CPY_STAGING_TO_APP_state_WHEN_flash_write_fails_THEN_aborts_with_APP_SECTOR_CORRUPTED);
    printf("\n");

    printf("[VERIFY_APP]-------------------------------------------\n");
    RUN_TEST(GIVEN_VERIFY_APP_state_WHEN_crc_matches_THEN_transitions_to_UPDATE_METADATA_AND_copy_retries_reset);
    RUN_TEST(GIVEN_VERIFY_APP_state_WHEN_crc_mismatch_AND_retries_left_THEN_copies_again);
    RUN_TEST(GIVEN_VERIFY_APP_state_WHEN_crc_mismatch_AND_socket_not_connected_THEN_still_copies_again);
    RUN_TEST(GIVEN_VERIFY_APP_state_WHEN_crc_mismatch_AND_retries_exhausted_THEN_aborts_with_APP_SECTOR_CORRUPTED);
    RUN_TEST(GIVEN_VERIFY_APP_state_WHEN_ticked_THEN_metadata_not_touched);
    printf("\n");

    printf("[UPDATE_METADATA]--------------------------------------\n");
    RUN_TEST(GIVEN_UPDATE_METADATA_state_WHEN_props_saved_THEN_new_firmware_recorded_AND_transitions_to_START_DISCONNECTING);
    RUN_TEST(GIVEN_UPDATE_METADATA_state_WHEN_get_props_fails_THEN_aborts_with_FLASH_AND_nothing_saved);
    RUN_TEST(GIVEN_UPDATE_METADATA_state_WHEN_save_props_fails_THEN_aborts_with_FLASH);
    printf("\n");

    printf("[Verify, copy and metadata flows]----------------------\n");
    RUN_TEST(GIVEN_downloaded_image_WHEN_updater_ticked_through_verify_copy_and_metadata_THEN_reaches_START_DISCONNECTING);
    RUN_TEST(GIVEN_app_crc_wrong_on_first_copy_WHEN_updater_ticked_THEN_copied_again_AND_succeeds);
    RUN_TEST(GIVEN_staging_crc_wrong_WHEN_connected_THEN_staging_erased_AND_download_restarts);
    printf("\n");

    printf("[START_DISCONNECTING]----------------------------------\n");
    RUN_TEST(GIVEN_START_DISCONNECTING_state_WHEN_not_connected_AND_no_error_THEN_transitions_to_FINISHED);
    RUN_TEST(GIVEN_START_DISCONNECTING_state_WHEN_not_connected_AND_error_set_THEN_transitions_to_ERROR_AND_keeps_error);
    RUN_TEST(GIVEN_START_DISCONNECTING_state_WHEN_connected_AND_task_started_THEN_transitions_to_DISCONNECTING);
    RUN_TEST(GIVEN_START_DISCONNECTING_state_WHEN_connected_AND_task_busy_THEN_state_stays_the_same);
    RUN_TEST(GIVEN_START_DISCONNECTING_state_WHEN_task_rejected_AND_no_error_THEN_transitions_to_ERROR_with_LOGIC);
    RUN_TEST(GIVEN_START_DISCONNECTING_state_WHEN_task_rejected_AND_error_already_set_THEN_original_error_kept);
    printf("\n");

    printf("[DISCONNECTING]----------------------------------------\n");
    RUN_TEST(GIVEN_DISCONNECTING_state_WHEN_ticked_THEN_disconnect_not_requested_again);
    RUN_TEST(GIVEN_disconnect_started_WHEN_connection_callback_reports_disconnected_THEN_FINISHED);
    printf("\n");

    printf("[updater_abort()]--------------------------------------\n");
    RUN_TEST(GIVEN_abort_WHEN_socket_connected_THEN_log_reports_is_connected_true);
    RUN_TEST(GIVEN_abort_in_wait_state_WHEN_timeout_THEN_log_names_the_error_and_the_state);
    RUN_TEST(GIVEN_abort_WHEN_error_already_set_THEN_error_is_overwritten_by_the_latest);
    RUN_TEST(GIVEN_abort_WHEN_state_is_not_a_known_state_THEN_log_uses_UPDATER_UNKNOWN);
    printf("\n");

    printf("[Full updates]-----------------------------------------\n");
    RUN_TEST(GIVEN_idle_updater_WHEN_update_started_AND_server_has_newer_firmware_THEN_ticked_through_to_FINISHED);
    RUN_TEST(GIVEN_idle_updater_WHEN_server_has_same_firmware_THEN_ends_in_FINISHED_without_touching_flash);
    RUN_TEST(GIVEN_update_failed_while_connected_WHEN_disconnect_completes_THEN_ends_in_ERROR_AND_can_be_restarted);
    printf("\n");

    return UNITY_END();
}
