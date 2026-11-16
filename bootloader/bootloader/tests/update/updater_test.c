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
    printf("\n");

    RUN_TEST(GIVEN_state_far_beyond_range_WHEN_updater_tick_called_THEN_nothing_happens);
    RUN_TEST(GIVEN_task_rejected_WHEN_abort_logs_THEN_message_contains_error_state_and_connection);

    return UNITY_END();
}
