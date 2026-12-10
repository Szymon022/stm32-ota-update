#include "esp32_init.h"
#include "esp32.h"
#include "unity.h"
#include "fff.h"
#include <stdio.h>

DEFINE_FFF_GLOBALS

FAKE_VALUE_FUNC(uint32_t, HAL_GetTick);
FAKE_VOID_FUNC(HAL_GPIO_WritePin, GPIO_TypeDef *, uint16_t, GPIO_PinState);
FAKE_VOID_FUNC(uart_flush, Uart *);
FAKE_VALUE_FUNC(uint16_t, uart_read, Uart *, uint8_t *, uint16_t);
FAKE_VOID_FUNC(esp32_reset_rx, Esp32 *);
FAKE_VALUE_FUNC(bool, parse_ready_status, uint8_t *, uint16_t);
FAKE_VALUE_FUNC(Esp32TaskStatus, esp32_send_at_command_async, Esp32 *, uint8_t *, uint16_t, Esp32AtCallback, uint32_t);
FAKE_VOID_FUNC(esp32_tick, Esp32 *);


static EspInit esp_init;
static Esp32 dummy_esp32;
static GPIO_TypeDef dummy_port;
static Uart dummy_uart;

#define EN_PIN 0x0004

static const uint8_t *rx_script;
static uint16_t rx_script_len;
static uint16_t rx_script_pos;

// Queue bytes that the next uart_read() calls will return, one at a time.
static void feed_rx_bytes(const uint8_t *data, uint16_t len)
{
    rx_script = data;
    rx_script_len = len;
    rx_script_pos = 0;
}

static void feed_rx(const char *str)
{
    feed_rx_bytes((const uint8_t *)str, (uint16_t)strlen(str));
}

static uint16_t scripted_uart_read(Uart *uart, uint8_t *dest, uint16_t length)
{
    (void)uart;
    uint16_t n = 0;
    while(n < length && rx_script_pos < rx_script_len) {
        dest[n++] = rx_script[rx_script_pos++];
    }
    return n;
}

static bool scripted_parse_ready(uint8_t *data, uint16_t length)
{
    static const char needle[] = "ready\r\n";
    const uint16_t needle_len = sizeof(needle) - 1;

    for(uint16_t i = 0; i + needle_len <= length; i++) {
        if(memcmp(data + i, needle, needle_len) == 0) return true;
    }
    return false;
}

void setUp(void)
{
    memset(&esp_init, 0, sizeof(EspInit));
    memset(&dummy_esp32, 0, sizeof(Esp32));

    rx_script = NULL;
    rx_script_len = 0;
    rx_script_pos = 0;
    uart_read_fake.custom_fake = scripted_uart_read;
    parse_ready_status_fake.custom_fake = scripted_parse_ready;

    esp32_send_at_command_async_fake.return_val = ESP32_TASK_STARTED;
    dummy_esp32.uart = &dummy_uart;
}

void tearDown(void)
{
    RESET_FAKE(esp32_send_at_command_async);
    RESET_FAKE(esp32_tick);
    RESET_FAKE(esp32_reset_rx);

    RESET_FAKE(HAL_GetTick);
    RESET_FAKE(HAL_GPIO_WritePin);

    RESET_FAKE(uart_flush);
    RESET_FAKE(uart_read);

    RESET_FAKE(parse_ready_status);
}

void GIVEN_ESP_INIT_DISCONNECT_state_WHEN_espinit_tick_called_AND_task_started_THEN_sends_CIPCLOSE_AND_transitions_to_wait(void)
{
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_DISCONNECT;
    esp32_send_at_command_async_fake.return_val = ESP32_TASK_STARTED;

    espinit_tick(&esp_init);

    TEST_ASSERT_EQUAL(ESP_INIT_WAIT_DISCONNECT, esp_init.state);

    TEST_ASSERT_EQUAL(1, esp32_tick_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(&dummy_esp32, esp32_tick_fake.arg0_val);

    TEST_ASSERT_EQUAL(1, esp32_send_at_command_async_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(&dummy_esp32, esp32_send_at_command_async_fake.arg0_val);
    TEST_ASSERT_EQUAL_STRING_LEN("AT+CIPCLOSE\r\n", (char *)esp32_send_at_command_async_fake.arg1_val, 13);
    TEST_ASSERT_EQUAL(13, esp32_send_at_command_async_fake.arg2_val);
    TEST_ASSERT_NOT_NULL(esp32_send_at_command_async_fake.arg3_val);
    TEST_ASSERT_EQUAL(10000, esp32_send_at_command_async_fake.arg4_val);
}

void GIVEN_ESP_INIT_DISCONNECT_state_WHEN_espinit_tick_called_AND_task_rejected_THEN_transitions_to_ESP_INIT_ERROR(void)
{
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_DISCONNECT;
    esp32_send_at_command_async_fake.return_val = ESP32_TASK_REJECTED;

    espinit_tick(&esp_init);

    TEST_ASSERT_EQUAL(ESP_INIT_ERROR, esp_init.state);
    TEST_ASSERT_EQUAL(1, esp32_send_at_command_async_fake.call_count);
    TEST_ASSERT_EQUAL(1, esp32_tick_fake.call_count);
}

void GIVEN_ESP_INIT_DISCONNECT_state_WHEN_espinit_tick_called_AND_task_busy_THEN_state_stays_the_same(void)
{
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_DISCONNECT;
    esp32_send_at_command_async_fake.return_val = ESP32_TASK_BUSY;

    espinit_tick(&esp_init);

    TEST_ASSERT_EQUAL(ESP_INIT_DISCONNECT, esp_init.state);
    TEST_ASSERT_EQUAL(1, esp32_send_at_command_async_fake.call_count);
    TEST_ASSERT_EQUAL(1, esp32_tick_fake.call_count);
}

void GIVEN_ESP_INIT_WAIT_DISCONNECT_state_WHEN_espinit_tick_called_THEN_only_engine_ticked_AND_state_stays_the_same(void)
{
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_WAIT_DISCONNECT;

    espinit_tick(&esp_init);

    TEST_ASSERT_EQUAL(ESP_INIT_WAIT_DISCONNECT, esp_init.state);
    TEST_ASSERT_EQUAL(0, esp32_send_at_command_async_fake.call_count);
    TEST_ASSERT_EQUAL(1, esp32_tick_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(&dummy_esp32, esp32_tick_fake.arg0_val);
}

void GIVEN_ESP_INIT_WAIT_DISCONNECT_state_WHEN_callback_invoked_with_OK_THEN_transitions_to_TRIGGER_RESET(void)
{
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_DISCONNECT;
    esp32_send_at_command_async_fake.return_val = ESP32_TASK_STARTED;

    espinit_tick(&esp_init);
    TEST_ASSERT_EQUAL(ESP_INIT_WAIT_DISCONNECT, esp_init.state);

    Esp32AtCallback cb = esp32_send_at_command_async_fake.arg3_val;
    TEST_ASSERT_NOT_NULL(cb);

    cb(ESP32_OK, NULL, 0, dummy_esp32.context);

    TEST_ASSERT_EQUAL(ESP_INIT_TRIGGER_RESET, esp_init.state);
}

void GIVEN_ESP_INIT_WAIT_DISCONNECT_state_WHEN_callback_invoked_with_any_failure_status_THEN_still_transitions_to_TRIGGER_RESET(void)
{
    Esp32Status statuses[] = { ESP32_ERROR, ESP32_TIMEOUT, ESP32_OVERFLOW };

    for(uint8_t i = 0; i < sizeof(statuses) / sizeof(statuses[0]); i++) {
        espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123", &dummy_port, EN_PIN);
        esp_init.state = ESP_INIT_DISCONNECT;
        esp32_send_at_command_async_fake.return_val = ESP32_TASK_STARTED;

        espinit_tick(&esp_init);
        TEST_ASSERT_EQUAL(ESP_INIT_WAIT_DISCONNECT, esp_init.state);

        Esp32AtCallback cb = esp32_send_at_command_async_fake.arg3_val;
        TEST_ASSERT_NOT_NULL(cb);

        cb(statuses[i], NULL, 0, dummy_esp32.context);

        TEST_ASSERT_EQUAL(ESP_INIT_TRIGGER_RESET, esp_init.state);
    }
}

void GIVEN_ESP_INIT_WAIT_DISCONNECT_state_WHEN_callback_invoked_with_NULL_context_THEN_nothing_happens(void)
{
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_DISCONNECT;
    esp32_send_at_command_async_fake.return_val = ESP32_TASK_STARTED;

    espinit_tick(&esp_init);

    Esp32AtCallback cb = esp32_send_at_command_async_fake.arg3_val;
    TEST_ASSERT_NOT_NULL(cb);

    cb(ESP32_OK, NULL, 0, NULL);

    TEST_ASSERT_EQUAL(ESP_INIT_WAIT_DISCONNECT, esp_init.state);
}

void GIVEN_ESP_INIT_TRIGGER_RESET_state_WHEN_espinit_tick_called_first_time_THEN_clears_rx_AND_pulls_enable_low_AND_starts_pulse(void)
{
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_TRIGGER_RESET;
    esp_init.triggering_reset = false;
    dummy_esp32.response_length = 42;
    HAL_GetTick_fake.return_val = 1000;

    espinit_tick(&esp_init);

    // still in TRIGGER_RESET, pulse started
    TEST_ASSERT_EQUAL(ESP_INIT_TRIGGER_RESET, esp_init.state);
    TEST_ASSERT_TRUE(esp_init.triggering_reset);
    TEST_ASSERT_EQUAL(1000, esp_init.last_reset_time_ms);

    // rx state cleaned
    TEST_ASSERT_EQUAL(1, uart_flush_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(&dummy_uart, uart_flush_fake.arg0_val);
    TEST_ASSERT_EQUAL(0, dummy_esp32.response_length);
    TEST_ASSERT_EQUAL(1, esp32_reset_rx_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(&dummy_esp32, esp32_reset_rx_fake.arg0_val);

    // enable pin pulled low
    TEST_ASSERT_EQUAL(1, HAL_GPIO_WritePin_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(&dummy_port, HAL_GPIO_WritePin_fake.arg0_val);
    TEST_ASSERT_EQUAL(EN_PIN, HAL_GPIO_WritePin_fake.arg1_val);
    TEST_ASSERT_EQUAL(GPIO_PIN_RESET, HAL_GPIO_WritePin_fake.arg2_val);

    // engine must not be ticked while resetting
    TEST_ASSERT_EQUAL(0, esp32_tick_fake.call_count);
    TEST_ASSERT_EQUAL(0, esp32_send_at_command_async_fake.call_count);
}

void GIVEN_ESP_INIT_TRIGGER_RESET_state_WHEN_espinit_tick_called_AND_pulse_time_not_elapsed_THEN_nothing_changes(void)
{
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_TRIGGER_RESET;
    esp_init.triggering_reset = true;
    esp_init.last_reset_time_ms = 1000;
    HAL_GetTick_fake.return_val = 1010;

    espinit_tick(&esp_init);

    TEST_ASSERT_EQUAL(ESP_INIT_TRIGGER_RESET, esp_init.state);
    TEST_ASSERT_TRUE(esp_init.triggering_reset);
    TEST_ASSERT_EQUAL(1000, esp_init.last_reset_time_ms);
    TEST_ASSERT_EQUAL(0, HAL_GPIO_WritePin_fake.call_count);
    TEST_ASSERT_EQUAL(0, uart_flush_fake.call_count);
    TEST_ASSERT_EQUAL(0, esp32_reset_rx_fake.call_count);
    TEST_ASSERT_EQUAL(0, esp32_tick_fake.call_count);
}

void GIVEN_ESP_INIT_TRIGGER_RESET_state_WHEN_espinit_tick_called_AND_exactly_20ms_elapsed_THEN_still_waiting(void)
{
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_TRIGGER_RESET;
    esp_init.triggering_reset = true;
    esp_init.last_reset_time_ms = 1000;
    HAL_GetTick_fake.return_val = 1020; // 20 is not > 20

    espinit_tick(&esp_init);

    TEST_ASSERT_EQUAL(ESP_INIT_TRIGGER_RESET, esp_init.state);
    TEST_ASSERT_TRUE(esp_init.triggering_reset);
    TEST_ASSERT_EQUAL(0, HAL_GPIO_WritePin_fake.call_count);
    TEST_ASSERT_EQUAL(0, esp32_tick_fake.call_count);
}

void GIVEN_ESP_INIT_TRIGGER_RESET_state_WHEN_espinit_tick_called_AND_pulse_time_elapsed_THEN_releases_enable_AND_transitions_to_WAIT_RESET(void)
{
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_TRIGGER_RESET;
    esp_init.triggering_reset = true;
    esp_init.last_reset_time_ms = 1000;
    esp_init.ready_size = 5; // stale data from a previous attempt
    HAL_GetTick_fake.return_val = 1021;

    espinit_tick(&esp_init);

    TEST_ASSERT_EQUAL(ESP_INIT_WAIT_RESET, esp_init.state);
    TEST_ASSERT_FALSE(esp_init.triggering_reset);
    TEST_ASSERT_EQUAL(0, esp_init.ready_size);
    TEST_ASSERT_EQUAL(1021, esp_init.last_reset_time_ms); // start of the ready timeout

    TEST_ASSERT_EQUAL(1, HAL_GPIO_WritePin_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(&dummy_port, HAL_GPIO_WritePin_fake.arg0_val);
    TEST_ASSERT_EQUAL(EN_PIN, HAL_GPIO_WritePin_fake.arg1_val);
    TEST_ASSERT_EQUAL(GPIO_PIN_SET, HAL_GPIO_WritePin_fake.arg2_val);

    // no second flush/reset_rx, and engine still not ticked
    TEST_ASSERT_EQUAL(0, uart_flush_fake.call_count);
    TEST_ASSERT_EQUAL(0, esp32_reset_rx_fake.call_count);
    TEST_ASSERT_EQUAL(0, esp32_tick_fake.call_count);
}

void GIVEN_ESP_INIT_TRIGGER_RESET_state_WHEN_tick_counter_wraps_around_THEN_elapsed_time_computed_correctly(void)
{
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_TRIGGER_RESET;
    esp_init.triggering_reset = true;
    esp_init.last_reset_time_ms = 0xFFFFFFF0u;
    HAL_GetTick_fake.return_val = 0x00000010u; // 32 ms later across the wrap

    espinit_tick(&esp_init);

    TEST_ASSERT_EQUAL(ESP_INIT_WAIT_RESET, esp_init.state);
    TEST_ASSERT_EQUAL(GPIO_PIN_SET, HAL_GPIO_WritePin_fake.arg2_val);
}

void GIVEN_ESP_INIT_TRIGGER_RESET_state_WHEN_espinit_tick_called_across_multiple_ticks_THEN_pin_pulsed_low_then_high_exactly_once(void)
{
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_TRIGGER_RESET;
    esp_init.triggering_reset = false;

    // tick 1: start pulse
    HAL_GetTick_fake.return_val = 500;
    espinit_tick(&esp_init);
    TEST_ASSERT_EQUAL(ESP_INIT_TRIGGER_RESET, esp_init.state);

    // tick 2: mid-pulse
    HAL_GetTick_fake.return_val = 510;
    espinit_tick(&esp_init);
    TEST_ASSERT_EQUAL(ESP_INIT_TRIGGER_RESET, esp_init.state);

    // tick 3: pulse finished
    HAL_GetTick_fake.return_val = 521;
    espinit_tick(&esp_init);
    TEST_ASSERT_EQUAL(ESP_INIT_WAIT_RESET, esp_init.state);

    TEST_ASSERT_EQUAL(2, HAL_GPIO_WritePin_fake.call_count);
    TEST_ASSERT_EQUAL(GPIO_PIN_RESET, HAL_GPIO_WritePin_fake.arg2_history[0]);
    TEST_ASSERT_EQUAL(GPIO_PIN_SET, HAL_GPIO_WritePin_fake.arg2_history[1]);
    TEST_ASSERT_EQUAL(1, uart_flush_fake.call_count);
    TEST_ASSERT_EQUAL(1, esp32_reset_rx_fake.call_count);
    TEST_ASSERT_EQUAL(0, esp32_tick_fake.call_count);
}

void GIVEN_ESP_INIT_WAIT_RESET_state_WHEN_ready_received_THEN_transitions_to_DISABLING_ECHO_AND_engine_ticked(void)
{
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_WAIT_RESET;
    esp_init.last_reset_time_ms = 1000;
    HAL_GetTick_fake.return_val = 1100;

    feed_rx("ready\r\n");

    espinit_tick(&esp_init);

    TEST_ASSERT_EQUAL(ESP_INIT_DISABLING_ECHO, esp_init.state);
    TEST_ASSERT_EQUAL(0, esp_init.ready_size);

    // bytes are read one at a time from the esp's uart
    TEST_ASSERT_EQUAL_PTR(&dummy_uart, uart_read_fake.arg0_val);
    TEST_ASSERT_EQUAL(1, uart_read_fake.arg2_val);

    // state is no longer a reset state, so the engine is ticked this very tick
    TEST_ASSERT_EQUAL(1, esp32_tick_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(&dummy_esp32, esp32_tick_fake.arg0_val);
    // but the echo command is only sent on the next tick
    TEST_ASSERT_EQUAL(0, esp32_send_at_command_async_fake.call_count);
}

void GIVEN_ESP_INIT_WAIT_RESET_state_WHEN_ready_received_THEN_stops_reading_AND_leaves_remaining_bytes_in_uart(void)
{
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_WAIT_RESET;
    esp_init.last_reset_time_ms = 1000;
    HAL_GetTick_fake.return_val = 1100;

    feed_rx("ready\r\nXYZ");

    espinit_tick(&esp_init);

    TEST_ASSERT_EQUAL(ESP_INIT_DISABLING_ECHO, esp_init.state);
    // 7 bytes of "ready\r\n" consumed, "XYZ" still waiting for esp32_tick
    TEST_ASSERT_EQUAL(7, rx_script_pos);
    TEST_ASSERT_EQUAL(7, uart_read_fake.call_count);
}

void GIVEN_ESP_INIT_WAIT_RESET_state_WHEN_no_bytes_available_AND_timeout_not_reached_THEN_state_stays_the_same_AND_engine_not_ticked(void)
{
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_WAIT_RESET;
    esp_init.last_reset_time_ms = 1000;
    HAL_GetTick_fake.return_val = 5000;

    espinit_tick(&esp_init);

    TEST_ASSERT_EQUAL(ESP_INIT_WAIT_RESET, esp_init.state);
    TEST_ASSERT_EQUAL(0, esp_init.ready_size);
    TEST_ASSERT_EQUAL(1, uart_read_fake.call_count);
    TEST_ASSERT_EQUAL(0, parse_ready_status_fake.call_count);
    TEST_ASSERT_EQUAL(0, esp32_tick_fake.call_count);
}

void GIVEN_ESP_INIT_WAIT_RESET_state_WHEN_partial_ready_received_THEN_bytes_buffered_AND_state_stays_the_same(void)
{
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_WAIT_RESET;
    esp_init.last_reset_time_ms = 1000;
    HAL_GetTick_fake.return_val = 1100;

    feed_rx("rea");

    espinit_tick(&esp_init);

    TEST_ASSERT_EQUAL(ESP_INIT_WAIT_RESET, esp_init.state);
    TEST_ASSERT_EQUAL(3, esp_init.ready_size);
    TEST_ASSERT_EQUAL_UINT8_ARRAY("rea", esp_init.ready_buffer, 3);
    TEST_ASSERT_EQUAL(3, parse_ready_status_fake.call_count);
    TEST_ASSERT_EQUAL(0, esp32_tick_fake.call_count);
}

void GIVEN_ESP_INIT_WAIT_RESET_state_WHEN_ready_split_across_ticks_THEN_transitions_to_DISABLING_ECHO(void)
{
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_WAIT_RESET;
    esp_init.last_reset_time_ms = 1000;

    // tick 1: first half
    HAL_GetTick_fake.return_val = 1100;
    feed_rx("rea");
    espinit_tick(&esp_init);
    TEST_ASSERT_EQUAL(ESP_INIT_WAIT_RESET, esp_init.state);
    TEST_ASSERT_EQUAL(3, esp_init.ready_size);

    // tick 2: second half
    HAL_GetTick_fake.return_val = 1200;
    feed_rx("dy\r\n");
    espinit_tick(&esp_init);

    TEST_ASSERT_EQUAL(ESP_INIT_DISABLING_ECHO, esp_init.state);
    TEST_ASSERT_EQUAL(0, esp_init.ready_size);
}

void GIVEN_ESP_INIT_WAIT_RESET_state_WHEN_boot_garbage_precedes_ready_THEN_ready_still_detected(void)
{
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_WAIT_RESET;
    esp_init.last_reset_time_ms = 1000;
    HAL_GetTick_fake.return_val = 1100;

    // 8 bytes of noise + 7 of "ready\r\n" = 15, fits in the 16 byte buffer
    feed_rx("\xE2\x80\x99garb\nready\r\n");

    espinit_tick(&esp_init);

    TEST_ASSERT_EQUAL(ESP_INIT_DISABLING_ECHO, esp_init.state);
}

void GIVEN_ESP_INIT_WAIT_RESET_state_WHEN_more_bytes_than_buffer_size_received_THEN_oldest_bytes_dropped_AND_size_capped(void)
{
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_WAIT_RESET;
    esp_init.last_reset_time_ms = 1000;
    HAL_GetTick_fake.return_val = 1100;

    feed_rx("0123456789ABCDEFGHIJ"); // 20 bytes, buffer holds 16

    espinit_tick(&esp_init);

    TEST_ASSERT_EQUAL(ESP_INIT_WAIT_RESET, esp_init.state);
    TEST_ASSERT_EQUAL(sizeof(esp_init.ready_buffer), esp_init.ready_size);
    // first 4 bytes slid out
    TEST_ASSERT_EQUAL_UINT8_ARRAY("456789ABCDEFGHIJ", esp_init.ready_buffer, 16);
}

void GIVEN_ESP_INIT_WAIT_RESET_state_WHEN_ready_arrives_after_buffer_overflowed_THEN_ready_still_detected(void)
{
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_WAIT_RESET;
    esp_init.last_reset_time_ms = 1000;
    HAL_GetTick_fake.return_val = 1100;

    uint8_t stream[37];
    memset(stream, 'X', 30);
    memcpy(stream + 30, "ready\r\n", 7);
    feed_rx_bytes(stream, sizeof(stream));

    espinit_tick(&esp_init);

    TEST_ASSERT_EQUAL(ESP_INIT_DISABLING_ECHO, esp_init.state);
    TEST_ASSERT_EQUAL(0, esp_init.ready_size);
}

void GIVEN_ESP_INIT_WAIT_RESET_state_WHEN_timeout_reached_THEN_transitions_to_ESP_INIT_ERROR(void)
{
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_WAIT_RESET;
    esp_init.last_reset_time_ms = 1000;
    HAL_GetTick_fake.return_val = 11000; // exactly 10000 elapsed, check is >=

    espinit_tick(&esp_init);

    TEST_ASSERT_EQUAL(ESP_INIT_ERROR, esp_init.state);
    // ERROR is not a reset state, so the engine is ticked
    TEST_ASSERT_EQUAL(1, esp32_tick_fake.call_count);
}

void GIVEN_ESP_INIT_WAIT_RESET_state_WHEN_just_before_timeout_THEN_state_stays_the_same(void)
{
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_WAIT_RESET;
    esp_init.last_reset_time_ms = 1000;
    HAL_GetTick_fake.return_val = 10999; // 9999 elapsed

    espinit_tick(&esp_init);

    TEST_ASSERT_EQUAL(ESP_INIT_WAIT_RESET, esp_init.state);
    TEST_ASSERT_EQUAL(0, esp32_tick_fake.call_count);
}

void GIVEN_ESP_INIT_WAIT_RESET_state_WHEN_tick_counter_wraps_around_THEN_timeout_computed_correctly(void)
{
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_WAIT_RESET;
    esp_init.last_reset_time_ms = 0xFFFFFFF0u;
    HAL_GetTick_fake.return_val = 9984u; // 16 + 9984 = exactly 10000 across the wrap

    espinit_tick(&esp_init);

    TEST_ASSERT_EQUAL(ESP_INIT_ERROR, esp_init.state);
}

void GIVEN_ESP_INIT_WAIT_RESET_state_WHEN_bytes_keep_arriving_THEN_timeout_is_not_extended(void)
{
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_WAIT_RESET;
    esp_init.last_reset_time_ms = 1000;
    HAL_GetTick_fake.return_val = 11000;

    feed_rx("noise but no ready"); // activity does not reset the timeout

    espinit_tick(&esp_init);

    TEST_ASSERT_EQUAL(ESP_INIT_ERROR, esp_init.state);
}

void GIVEN_ESP_INIT_WAIT_RESET_state_WHEN_ready_received_on_same_tick_as_timeout_THEN_ready_wins(void)
{
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_WAIT_RESET;
    esp_init.last_reset_time_ms = 1000;
    HAL_GetTick_fake.return_val = 11000;

    feed_rx("ready\r\n");

    espinit_tick(&esp_init);

    TEST_ASSERT_EQUAL(ESP_INIT_DISABLING_ECHO, esp_init.state);
}

void GIVEN_NULL_pointers_WHEN_espinit_called_THEN_returns_false_AND_no_state_changed(void)
{
    char ssid[] = "TestSSID";
    char pass[] = "TestPass";

    TEST_ASSERT_FALSE(espinit(NULL, &dummy_esp32, ssid, pass, &dummy_port, EN_PIN));

    TEST_ASSERT_FALSE(espinit(&esp_init, NULL, ssid, pass, &dummy_port, EN_PIN));

    TEST_ASSERT_NULL(esp_init.esp);
    TEST_ASSERT_NULL(esp_init.wifi_ssid);
    TEST_ASSERT_NULL(esp_init.wifi_passwd);
}

void GIVEN_valid_arguments_WHEN_espinit_called_THEN_returns_true_AND_fields_are_initialized(void)
{
    char ssid[] = "MyWiFi";
    char pass[] = "Secret123";

    bool result = espinit(&esp_init, &dummy_esp32, ssid, pass, &dummy_port, EN_PIN);

    TEST_ASSERT_TRUE(result);
    TEST_ASSERT_EQUAL(ESP_INIT_DISCONNECT, esp_init.state);
    TEST_ASSERT_EQUAL_PTR(&dummy_esp32, esp_init.esp);
    TEST_ASSERT_EQUAL_PTR(ssid, esp_init.wifi_ssid);
    TEST_ASSERT_EQUAL_PTR(pass, esp_init.wifi_passwd);

    TEST_ASSERT_EQUAL_PTR(&esp_init, dummy_esp32.context);
}

void GIVEN_NULL_pointer_WHEN_espinit_tick_called_THEN_returns_safely_without_crash(void)
{
    espinit_tick(NULL);

    TEST_ASSERT_EQUAL(0, esp32_send_at_command_async_fake.call_count);
    TEST_ASSERT_EQUAL(0, esp32_tick_fake.call_count);
}

void GIVEN_ESP_INIT_DISABLING_ECHO_state_WHEN_espinit_tick_called_AND_task_started_THEN_sends_ATE0_AND_transitions_to_wait(void)
{
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_DISABLING_ECHO;
    esp32_send_at_command_async_fake.return_val = ESP32_TASK_STARTED;

    espinit_tick(&esp_init);

    // Verify state transition
    TEST_ASSERT_EQUAL(ESP_INIT_WAIT_DISABLING_ECHO, esp_init.state);

    // Verify esp32_tick invoked for underlying engine
    TEST_ASSERT_EQUAL(1, esp32_tick_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(&dummy_esp32, esp32_tick_fake.arg0_val);

    // Verify esp32_send_at_command_async parameters
    TEST_ASSERT_EQUAL(1, esp32_send_at_command_async_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(&dummy_esp32, esp32_send_at_command_async_fake.arg0_val);
    TEST_ASSERT_EQUAL_STRING_LEN("ATE0\r\n", (char *)esp32_send_at_command_async_fake.arg1_val, 6);
    TEST_ASSERT_EQUAL(6, esp32_send_at_command_async_fake.arg2_val);
    TEST_ASSERT_NOT_NULL(esp32_send_at_command_async_fake.arg3_val);
    TEST_ASSERT_EQUAL(5000, esp32_send_at_command_async_fake.arg4_val);
}

void GIVEN_ESP_INIT_DISABLING_ECHO_state_WHEN_espinit_tick_called_AND_task_rejected_THEN_transitions_to_ESP_INIT_ERROR(void)
{
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_DISABLING_ECHO;
    esp32_send_at_command_async_fake.return_val = ESP32_TASK_REJECTED;

    espinit_tick(&esp_init);

    TEST_ASSERT_EQUAL(ESP_INIT_ERROR, esp_init.state);
    TEST_ASSERT_EQUAL(1, esp32_send_at_command_async_fake.call_count);
    TEST_ASSERT_EQUAL(1, esp32_tick_fake.call_count);
}

void GIVEN_ESP_INIT_DISABLING_ECHO_state_WHEN_espinit_tick_called_AND_task_busy_THEN_state_stays_the_same(void)
{
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_DISABLING_ECHO;
    esp32_send_at_command_async_fake.return_val = ESP32_TASK_BUSY;

    espinit_tick(&esp_init);

    TEST_ASSERT_EQUAL(ESP_INIT_DISABLING_ECHO, esp_init.state);
    TEST_ASSERT_EQUAL(1, esp32_send_at_command_async_fake.call_count);
    TEST_ASSERT_EQUAL(1, esp32_tick_fake.call_count);
}

void GIVEN_ESP_INIT_WAIT_DISABLING_ECHO_state_WHEN_callback_invoked_with_OK_THEN_transitions_to_ENABLING_STATION_MODE(void)
{
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_DISABLING_ECHO;
    esp32_send_at_command_async_fake.return_val = ESP32_TASK_STARTED;

    espinit_tick(&esp_init);
    TEST_ASSERT_EQUAL(ESP_INIT_WAIT_DISABLING_ECHO, esp_init.state);

    // Retrieve and invoke captured on_echo_disable callback directly
    Esp32AtCallback cb = esp32_send_at_command_async_fake.arg3_val;
    TEST_ASSERT_NOT_NULL(cb);

    cb(ESP32_OK, NULL, 0, dummy_esp32.context);

    TEST_ASSERT_EQUAL(ESP_INIT_ENABLING_STATION_MODE, esp_init.state);
}

void GIVEN_ESP_INIT_WAIT_DISABLING_ECHO_state_WHEN_callback_invoked_with_error_THEN_transitions_to_ESP_INIT_ERROR(void)
{
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_DISABLING_ECHO;
    esp32_send_at_command_async_fake.return_val = ESP32_TASK_STARTED;

    espinit_tick(&esp_init);
    TEST_ASSERT_EQUAL(ESP_INIT_WAIT_DISABLING_ECHO, esp_init.state);

    Esp32AtCallback cb = esp32_send_at_command_async_fake.arg3_val;
    TEST_ASSERT_NOT_NULL(cb);

    cb(ESP32_ERROR, NULL, 0, dummy_esp32.context);

    TEST_ASSERT_EQUAL(ESP_INIT_ERROR, esp_init.state);
}

void GIVEN_ESP_INIT_WAIT_DISABLING_ECHO_state_WHEN_callback_invoked_with_NULL_context_THEN_nothing_happens(void)
{
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_DISABLING_ECHO;
    esp32_send_at_command_async_fake.return_val = ESP32_TASK_STARTED;

    espinit_tick(&esp_init);

    Esp32AtCallback cb = esp32_send_at_command_async_fake.arg3_val;
    TEST_ASSERT_NOT_NULL(cb);

    cb(ESP32_OK, NULL, 0, NULL);

    // State stays wait disabling echo because NULL context guard triggered
    TEST_ASSERT_EQUAL(ESP_INIT_WAIT_DISABLING_ECHO, esp_init.state);
}

void GIVEN_ESP_INIT_ENABLING_STATION_MODE_state_WHEN_espinit_tick_called_AND_task_started_THEN_sends_CWMODE_AND_transitions_to_wait(void)
{
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_ENABLING_STATION_MODE;
    esp32_send_at_command_async_fake.return_val = ESP32_TASK_STARTED;

    espinit_tick(&esp_init);

    // Verify state transition
    TEST_ASSERT_EQUAL(ESP_INIT_WAIT_ENABLING_STATION_MODE, esp_init.state);

    // Verify underlying engine tick
    TEST_ASSERT_EQUAL(1, esp32_tick_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(&dummy_esp32, esp32_tick_fake.arg0_val);

    // Verify command parameters
    TEST_ASSERT_EQUAL(1, esp32_send_at_command_async_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(&dummy_esp32, esp32_send_at_command_async_fake.arg0_val);
    TEST_ASSERT_EQUAL_STRING_LEN("AT+CWMODE=1\r\n", (char *)esp32_send_at_command_async_fake.arg1_val, 13);
    TEST_ASSERT_EQUAL(13, esp32_send_at_command_async_fake.arg2_val);
    TEST_ASSERT_NOT_NULL(esp32_send_at_command_async_fake.arg3_val);
    TEST_ASSERT_EQUAL(5000, esp32_send_at_command_async_fake.arg4_val);
}

void GIVEN_ESP_INIT_ENABLING_STATION_MODE_state_WHEN_espinit_tick_called_AND_task_rejected_THEN_transitions_to_ESP_INIT_ERROR(void)
{
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_ENABLING_STATION_MODE;
    esp32_send_at_command_async_fake.return_val = ESP32_TASK_REJECTED;

    espinit_tick(&esp_init);

    TEST_ASSERT_EQUAL(ESP_INIT_ERROR, esp_init.state);
    TEST_ASSERT_EQUAL(1, esp32_send_at_command_async_fake.call_count);
    TEST_ASSERT_EQUAL(1, esp32_tick_fake.call_count);
}

void GIVEN_ESP_INIT_ENABLING_STATION_MODE_state_WHEN_espinit_tick_called_AND_task_busy_THEN_state_stays_the_same(void)
{
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_ENABLING_STATION_MODE;
    esp32_send_at_command_async_fake.return_val = ESP32_TASK_BUSY;

    espinit_tick(&esp_init);

    TEST_ASSERT_EQUAL(ESP_INIT_ENABLING_STATION_MODE, esp_init.state);
    TEST_ASSERT_EQUAL(1, esp32_send_at_command_async_fake.call_count);
    TEST_ASSERT_EQUAL(1, esp32_tick_fake.call_count);
}

void GIVEN_ESP_INIT_WAIT_ENABLING_STATION_MODE_state_WHEN_callback_invoked_with_OK_THEN_transitions_to_CONNECTING_WIFI(void)
{
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_ENABLING_STATION_MODE;
    esp32_send_at_command_async_fake.return_val = ESP32_TASK_STARTED;

    espinit_tick(&esp_init);
    TEST_ASSERT_EQUAL(ESP_INIT_WAIT_ENABLING_STATION_MODE, esp_init.state);

    // Retrieve and invoke captured on_station_mode_enable callback
    Esp32AtCallback cb = esp32_send_at_command_async_fake.arg3_val;
    TEST_ASSERT_NOT_NULL(cb);

    cb(ESP32_OK, NULL, 0, dummy_esp32.context);

    TEST_ASSERT_EQUAL(ESP_INIT_CONNECTING_WIFI, esp_init.state);
}

void GIVEN_ESP_INIT_WAIT_ENABLING_STATION_MODE_state_WHEN_callback_invoked_with_error_THEN_transitions_to_ESP_INIT_ERROR(void)
{
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_ENABLING_STATION_MODE;
    esp32_send_at_command_async_fake.return_val = ESP32_TASK_STARTED;

    espinit_tick(&esp_init);
    TEST_ASSERT_EQUAL(ESP_INIT_WAIT_ENABLING_STATION_MODE, esp_init.state);

    Esp32AtCallback cb = esp32_send_at_command_async_fake.arg3_val;
    TEST_ASSERT_NOT_NULL(cb);

    cb(ESP32_ERROR, NULL, 0, dummy_esp32.context);

    TEST_ASSERT_EQUAL(ESP_INIT_ERROR, esp_init.state);
}

void GIVEN_ESP_INIT_WAIT_ENABLING_STATION_MODE_state_WHEN_callback_invoked_with_NULL_context_THEN_nothing_happens(void)
{
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_ENABLING_STATION_MODE;
    esp32_send_at_command_async_fake.return_val = ESP32_TASK_STARTED;

    espinit_tick(&esp_init);

    Esp32AtCallback cb = esp32_send_at_command_async_fake.arg3_val;
    TEST_ASSERT_NOT_NULL(cb);

    cb(ESP32_OK, NULL, 0, NULL);

    TEST_ASSERT_EQUAL(ESP_INIT_WAIT_ENABLING_STATION_MODE, esp_init.state);
}

void GIVEN_ESP_INIT_CONNECTING_WIFI_state_WHEN_espinit_tick_called_AND_task_started_THEN_formats_CWJAP_AND_transitions_to_wait(void)
{
    espinit(&esp_init, &dummy_esp32, "HomeNet", "SuperSecretKey", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_CONNECTING_WIFI;
    esp32_send_at_command_async_fake.return_val = ESP32_TASK_STARTED;

    char expected_cmd[] = "AT+CWJAP=\"HomeNet\",\"SuperSecretKey\"\r\n";
    uint16_t expected_len = strlen(expected_cmd);

    espinit_tick(&esp_init);

    // Verify state transition
    TEST_ASSERT_EQUAL(ESP_INIT_WAIT_CONNECTING_WIFI, esp_init.state);

    // Verify engine tick
    TEST_ASSERT_EQUAL(1, esp32_tick_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(&dummy_esp32, esp32_tick_fake.arg0_val);

    // Verify formatted command string and parameters
    TEST_ASSERT_EQUAL(1, esp32_send_at_command_async_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(&dummy_esp32, esp32_send_at_command_async_fake.arg0_val);
    TEST_ASSERT_EQUAL_STRING_LEN(expected_cmd, (char *)esp32_send_at_command_async_fake.arg1_val, expected_len);
    TEST_ASSERT_EQUAL(expected_len, esp32_send_at_command_async_fake.arg2_val);
    TEST_ASSERT_NOT_NULL(esp32_send_at_command_async_fake.arg3_val);
    TEST_ASSERT_EQUAL(15000, esp32_send_at_command_async_fake.arg4_val);
}

void GIVEN_ESP_INIT_CONNECTING_WIFI_state_WHEN_espinit_tick_called_AND_task_rejected_THEN_transitions_to_ESP_INIT_ERROR(void)
{
    espinit(&esp_init, &dummy_esp32, "HomeNet", "SuperSecretKey", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_CONNECTING_WIFI;
    esp32_send_at_command_async_fake.return_val = ESP32_TASK_REJECTED;

    espinit_tick(&esp_init);

    TEST_ASSERT_EQUAL(ESP_INIT_ERROR, esp_init.state);
    TEST_ASSERT_EQUAL(1, esp32_send_at_command_async_fake.call_count);
    TEST_ASSERT_EQUAL(1, esp32_tick_fake.call_count);
}

void GIVEN_ESP_INIT_CONNECTING_WIFI_state_WHEN_espinit_tick_called_AND_task_busy_THEN_state_stays_the_same(void)
{
    espinit(&esp_init, &dummy_esp32, "HomeNet", "SuperSecretKey", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_CONNECTING_WIFI;
    esp32_send_at_command_async_fake.return_val = ESP32_TASK_BUSY;

    espinit_tick(&esp_init);

    TEST_ASSERT_EQUAL(ESP_INIT_CONNECTING_WIFI, esp_init.state);
    TEST_ASSERT_EQUAL(1, esp32_send_at_command_async_fake.call_count);
    TEST_ASSERT_EQUAL(1, esp32_tick_fake.call_count);
}

void GIVEN_ESP_INIT_WAIT_CONNECTING_WIFI_state_WHEN_callback_invoked_with_OK_THEN_transitions_to_ESP_INIT_ENABLE_UPDATE_TIME(void)
{
    espinit(&esp_init, &dummy_esp32, "HomeNet", "SuperSecretKey", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_CONNECTING_WIFI;
    esp32_send_at_command_async_fake.return_val = ESP32_TASK_STARTED;

    espinit_tick(&esp_init);
    TEST_ASSERT_EQUAL(ESP_INIT_WAIT_CONNECTING_WIFI, esp_init.state);

    // Retrieve and invoke captured on_wifi_connect callback
    Esp32AtCallback cb = esp32_send_at_command_async_fake.arg3_val;
    TEST_ASSERT_NOT_NULL(cb);

    cb(ESP32_OK, NULL, 0, dummy_esp32.context);

    TEST_ASSERT_EQUAL(ESP_INIT_ENABLE_UPDATE_TIME, esp_init.state);
}

void GIVEN_ESP_INIT_WAIT_CONNECTING_WIFI_state_WHEN_callback_invoked_with_error_THEN_transitions_to_ESP_INIT_ERROR(void)
{
    espinit(&esp_init, &dummy_esp32, "HomeNet", "SuperSecretKey", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_CONNECTING_WIFI;
    esp32_send_at_command_async_fake.return_val = ESP32_TASK_STARTED;

    espinit_tick(&esp_init);
    TEST_ASSERT_EQUAL(ESP_INIT_WAIT_CONNECTING_WIFI, esp_init.state);

    Esp32AtCallback cb = esp32_send_at_command_async_fake.arg3_val;
    TEST_ASSERT_NOT_NULL(cb);

    cb(ESP32_ERROR, NULL, 0, dummy_esp32.context);

    TEST_ASSERT_EQUAL(ESP_INIT_ERROR, esp_init.state);
}

void GIVEN_ESP_INIT_WAIT_CONNECTING_WIFI_state_WHEN_callback_invoked_with_NULL_context_THEN_nothing_happens(void)
{
    espinit(&esp_init, &dummy_esp32, "HomeNet", "SuperSecretKey", &dummy_port, EN_PIN);
    esp_init.state = ESP_INIT_CONNECTING_WIFI;
    esp32_send_at_command_async_fake.return_val = ESP32_TASK_STARTED;

    espinit_tick(&esp_init);

    Esp32AtCallback cb = esp32_send_at_command_async_fake.arg3_val;
    TEST_ASSERT_NOT_NULL(cb);

    cb(ESP32_OK, NULL, 0, NULL);

    TEST_ASSERT_EQUAL(ESP_INIT_WAIT_CONNECTING_WIFI, esp_init.state);
}

int main(void)
{
    UNITY_BEGIN();

    printf("[espinit()]------------------------------------------\n");
    RUN_TEST(GIVEN_NULL_pointers_WHEN_espinit_called_THEN_returns_false_AND_no_state_changed);
    RUN_TEST(GIVEN_valid_arguments_WHEN_espinit_called_THEN_returns_true_AND_fields_are_initialized);

    printf("[espinit_tick()]--------------------\n");
    printf("Disconnect\n");
    RUN_TEST(GIVEN_ESP_INIT_DISCONNECT_state_WHEN_espinit_tick_called_AND_task_started_THEN_sends_CIPCLOSE_AND_transitions_to_wait);
    RUN_TEST(GIVEN_ESP_INIT_DISCONNECT_state_WHEN_espinit_tick_called_AND_task_rejected_THEN_transitions_to_ESP_INIT_ERROR);
    RUN_TEST(GIVEN_ESP_INIT_DISCONNECT_state_WHEN_espinit_tick_called_AND_task_busy_THEN_state_stays_the_same);
    RUN_TEST(GIVEN_ESP_INIT_WAIT_DISCONNECT_state_WHEN_espinit_tick_called_THEN_only_engine_ticked_AND_state_stays_the_same);
    RUN_TEST(GIVEN_ESP_INIT_WAIT_DISCONNECT_state_WHEN_callback_invoked_with_OK_THEN_transitions_to_TRIGGER_RESET);
    RUN_TEST(GIVEN_ESP_INIT_WAIT_DISCONNECT_state_WHEN_callback_invoked_with_any_failure_status_THEN_still_transitions_to_TRIGGER_RESET);
    RUN_TEST(GIVEN_ESP_INIT_WAIT_DISCONNECT_state_WHEN_callback_invoked_with_NULL_context_THEN_nothing_happens);

    printf("Triggering reset\n");
    RUN_TEST(GIVEN_ESP_INIT_TRIGGER_RESET_state_WHEN_espinit_tick_called_first_time_THEN_clears_rx_AND_pulls_enable_low_AND_starts_pulse);
    RUN_TEST(GIVEN_ESP_INIT_TRIGGER_RESET_state_WHEN_espinit_tick_called_AND_pulse_time_not_elapsed_THEN_nothing_changes);
    RUN_TEST(GIVEN_ESP_INIT_TRIGGER_RESET_state_WHEN_espinit_tick_called_AND_exactly_20ms_elapsed_THEN_still_waiting);
    RUN_TEST(GIVEN_ESP_INIT_TRIGGER_RESET_state_WHEN_espinit_tick_called_AND_pulse_time_elapsed_THEN_releases_enable_AND_transitions_to_WAIT_RESET);
    RUN_TEST(GIVEN_ESP_INIT_TRIGGER_RESET_state_WHEN_tick_counter_wraps_around_THEN_elapsed_time_computed_correctly);
    RUN_TEST(GIVEN_ESP_INIT_TRIGGER_RESET_state_WHEN_espinit_tick_called_across_multiple_ticks_THEN_pin_pulsed_low_then_high_exactly_once);

    printf("Waiting for reset\n");
    RUN_TEST(GIVEN_ESP_INIT_WAIT_RESET_state_WHEN_ready_received_THEN_transitions_to_DISABLING_ECHO_AND_engine_ticked);
    RUN_TEST(GIVEN_ESP_INIT_WAIT_RESET_state_WHEN_ready_received_THEN_stops_reading_AND_leaves_remaining_bytes_in_uart);
    RUN_TEST(GIVEN_ESP_INIT_WAIT_RESET_state_WHEN_no_bytes_available_AND_timeout_not_reached_THEN_state_stays_the_same_AND_engine_not_ticked);
    RUN_TEST(GIVEN_ESP_INIT_WAIT_RESET_state_WHEN_partial_ready_received_THEN_bytes_buffered_AND_state_stays_the_same);
    RUN_TEST(GIVEN_ESP_INIT_WAIT_RESET_state_WHEN_ready_split_across_ticks_THEN_transitions_to_DISABLING_ECHO);
    RUN_TEST(GIVEN_ESP_INIT_WAIT_RESET_state_WHEN_boot_garbage_precedes_ready_THEN_ready_still_detected);
    RUN_TEST(GIVEN_ESP_INIT_WAIT_RESET_state_WHEN_more_bytes_than_buffer_size_received_THEN_oldest_bytes_dropped_AND_size_capped);
    RUN_TEST(GIVEN_ESP_INIT_WAIT_RESET_state_WHEN_ready_arrives_after_buffer_overflowed_THEN_ready_still_detected);
    RUN_TEST(GIVEN_ESP_INIT_WAIT_RESET_state_WHEN_timeout_reached_THEN_transitions_to_ESP_INIT_ERROR);
    RUN_TEST(GIVEN_ESP_INIT_WAIT_RESET_state_WHEN_just_before_timeout_THEN_state_stays_the_same);
    RUN_TEST(GIVEN_ESP_INIT_WAIT_RESET_state_WHEN_tick_counter_wraps_around_THEN_timeout_computed_correctly);
    RUN_TEST(GIVEN_ESP_INIT_WAIT_RESET_state_WHEN_bytes_keep_arriving_THEN_timeout_is_not_extended);
    RUN_TEST(GIVEN_ESP_INIT_WAIT_RESET_state_WHEN_ready_received_on_same_tick_as_timeout_THEN_ready_wins);

    printf("Disabling echo\n");
    RUN_TEST(GIVEN_NULL_pointer_WHEN_espinit_tick_called_THEN_returns_safely_without_crash);
    RUN_TEST(GIVEN_ESP_INIT_DISABLING_ECHO_state_WHEN_espinit_tick_called_AND_task_started_THEN_sends_ATE0_AND_transitions_to_wait);
    RUN_TEST(GIVEN_ESP_INIT_DISABLING_ECHO_state_WHEN_espinit_tick_called_AND_task_rejected_THEN_transitions_to_ESP_INIT_ERROR);
    RUN_TEST(GIVEN_ESP_INIT_DISABLING_ECHO_state_WHEN_espinit_tick_called_AND_task_busy_THEN_state_stays_the_same);
    RUN_TEST(GIVEN_ESP_INIT_WAIT_DISABLING_ECHO_state_WHEN_callback_invoked_with_OK_THEN_transitions_to_ENABLING_STATION_MODE);
    RUN_TEST(GIVEN_ESP_INIT_WAIT_DISABLING_ECHO_state_WHEN_callback_invoked_with_error_THEN_transitions_to_ESP_INIT_ERROR);
    RUN_TEST(GIVEN_ESP_INIT_WAIT_DISABLING_ECHO_state_WHEN_callback_invoked_with_NULL_context_THEN_nothing_happens);

    printf("Enabling station mode\n");
    RUN_TEST(GIVEN_ESP_INIT_ENABLING_STATION_MODE_state_WHEN_espinit_tick_called_AND_task_started_THEN_sends_CWMODE_AND_transitions_to_wait);
    RUN_TEST(GIVEN_ESP_INIT_ENABLING_STATION_MODE_state_WHEN_espinit_tick_called_AND_task_rejected_THEN_transitions_to_ESP_INIT_ERROR);
    RUN_TEST(GIVEN_ESP_INIT_ENABLING_STATION_MODE_state_WHEN_espinit_tick_called_AND_task_busy_THEN_state_stays_the_same);
    RUN_TEST(GIVEN_ESP_INIT_WAIT_ENABLING_STATION_MODE_state_WHEN_callback_invoked_with_OK_THEN_transitions_to_CONNECTING_WIFI);
    RUN_TEST(GIVEN_ESP_INIT_WAIT_ENABLING_STATION_MODE_state_WHEN_callback_invoked_with_error_THEN_transitions_to_ESP_INIT_ERROR);
    RUN_TEST(GIVEN_ESP_INIT_WAIT_ENABLING_STATION_MODE_state_WHEN_callback_invoked_with_NULL_context_THEN_nothing_happens);

    printf("Connecting WIFI\n");
    RUN_TEST(GIVEN_ESP_INIT_CONNECTING_WIFI_state_WHEN_espinit_tick_called_AND_task_started_THEN_formats_CWJAP_AND_transitions_to_wait);
    RUN_TEST(GIVEN_ESP_INIT_CONNECTING_WIFI_state_WHEN_espinit_tick_called_AND_task_rejected_THEN_transitions_to_ESP_INIT_ERROR);
    RUN_TEST(GIVEN_ESP_INIT_CONNECTING_WIFI_state_WHEN_espinit_tick_called_AND_task_busy_THEN_state_stays_the_same);
    RUN_TEST(GIVEN_ESP_INIT_WAIT_CONNECTING_WIFI_state_WHEN_callback_invoked_with_OK_THEN_transitions_to_ESP_INIT_ENABLE_UPDATE_TIME);
    RUN_TEST(GIVEN_ESP_INIT_WAIT_CONNECTING_WIFI_state_WHEN_callback_invoked_with_error_THEN_transitions_to_ESP_INIT_ERROR);
    RUN_TEST(GIVEN_ESP_INIT_WAIT_CONNECTING_WIFI_state_WHEN_callback_invoked_with_NULL_context_THEN_nothing_happens);

    return UNITY_END();
}
