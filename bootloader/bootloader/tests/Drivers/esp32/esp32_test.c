#include "circular_buffer.h"
#include "esp32.h"
#include "uart.h"
#include "uart_types.h"
#include "unity.h"
#include "fff.h"
#include "unity_internals.h"
#include <stddef.h>
#include <stdint.h>
#include <string.h>

DEFINE_FFF_GLOBALS;

FAKE_VALUE_FUNC(uint32_t, HAL_GetTick);
FAKE_VALUE_FUNC(uint16_t, uart_write, Uart *, const uint8_t *, const uint16_t);
FAKE_VALUE_FUNC(uint16_t, uart_read, Uart *, uint8_t *, uint16_t);
FAKE_VOID_FUNC(uart_flush, Uart *);

FAKE_VOID_FUNC(spy_at_callback, Esp32Status, uint8_t *, uint16_t, void *);
FAKE_VOID_FUNC(spy_ipd_callback, uint8_t *, uint16_t, void *);
FAKE_VOID_FUNC(spy_network_callback, Esp32NetworkEvent, void *);

static Esp32 esp;
static uint8_t tx_backing_buffer[1024];
static uint8_t rx_backing_buffer[1024];
static Uart uart;

static uint8_t at_response[1024];
static uint8_t ipd_data[1024];

static uint16_t mock_uart_read(Uart *uart, uint8_t *dest, uint16_t length) 
{
    uint16_t total_read = 0;
    for(uint16_t i = 0; i < length; i++) {
        if(!circ_buffer_read(&uart->rx_buffer, &dest[i])) return total_read;
        total_read += 1;
    }
    return total_read;
}

static void cpy_at_response(Esp32Status status, uint8_t *data, uint16_t length, void *context)
{
    if(length <= sizeof(at_response) && data != NULL) {
        memcpy(at_response, data, length);
    }
}

static void cpy_ipd_response(uint8_t *data, uint16_t length, void *context)
{
    if(length <= sizeof(ipd_data) && data != NULL) {
        memcpy(ipd_data, data, length);
    }
}

void setUp(void) {
    memset(tx_backing_buffer, 0, sizeof(tx_backing_buffer));
    memset(rx_backing_buffer, 0, sizeof(rx_backing_buffer));
    circ_buffer_init(&uart.rx_buffer, rx_backing_buffer, sizeof(rx_backing_buffer));
    circ_buffer_init(&uart.tx_buffer, tx_backing_buffer, sizeof(tx_backing_buffer));

    uart_read_fake.custom_fake = mock_uart_read;

    memset(&esp, 0, sizeof(Esp32));

    spy_at_callback_fake.custom_fake = cpy_at_response;
    spy_ipd_callback_fake.custom_fake = cpy_ipd_response;

    esp32_init(&esp, &uart, spy_ipd_callback, spy_network_callback, &uart);
}

void tearDown(void) {
    RESET_FAKE(HAL_GetTick);
    RESET_FAKE(uart_write);
    RESET_FAKE(uart_read);
    RESET_FAKE(uart_flush);

    RESET_FAKE(spy_at_callback);
    RESET_FAKE(spy_ipd_callback);
    RESET_FAKE(spy_network_callback);
}

void GIVEN_NULL_pointers_WHEN_esp32_init_called_THEN_false_returned(void)
{
    bool result = esp32_init(NULL, &uart, spy_ipd_callback, NULL, NULL);
    TEST_ASSERT_FALSE(result);

    result = esp32_init(&esp, NULL, spy_ipd_callback, NULL, NULL);
    TEST_ASSERT_FALSE(result);

    result = esp32_init(&esp, &uart, NULL, NULL, NULL);
    TEST_ASSERT_TRUE(result);
}

void WHEN_esp32_init_called_THEN_fields_are_set(void)
{
    TEST_ASSERT_TRUE(esp32_init(&esp, &uart, spy_ipd_callback, NULL, &esp));

    TEST_ASSERT_EQUAL_PTR(&uart, esp.uart);
    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);

    TEST_ASSERT_EQUAL(0, esp.send_length);
    TEST_ASSERT_EQUAL(0, esp.total_send);

    TEST_ASSERT_EQUAL(0, esp.response_length);

    TEST_ASSERT_EQUAL_PTR(spy_ipd_callback, esp.ipd_callback);
    TEST_ASSERT_EQUAL_PTR(&esp, esp.context);
}

void GIVEN_invalid_input_WHEN_esp32_send_at_command_async_called_THEN_ESP32_TASK_REJECTED_returned(void)
{
    Esp32TaskStatus result = esp32_send_at_command_async(NULL, (uint8_t *)"AT\r\n", 4, spy_at_callback, 500);

    TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, result);

    // null bytes
    result = esp32_send_at_command_async(&esp, NULL, 15, spy_at_callback, 500);
    TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, result);

    // 0 length
    result = esp32_send_at_command_async(&esp, (uint8_t *)"AT\r\n", 0, spy_at_callback, 500);
    TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, result);

    // 0 timeout
    result = esp32_send_at_command_async(&esp, (uint8_t *)"AT\r\n", 4, spy_at_callback, 0);
    TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, result);

    // length > max_length
    result = esp32_send_at_command_async(&esp, (uint8_t *)"AT\r\n", 10004, spy_at_callback, 500);
    TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, result);

    // null callback
    result = esp32_send_at_command_async(&esp, (uint8_t *)"AT\r\n", 10004, NULL, 500);
    TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, result);
}

void GIVEN_ESP32_IDLE_state_WHEN_esp32_send_at_command_async_called_THEN_ESP32_TASK_STARTED_returned_AND_transitioned_to_ESP32_SENDING_state(void)
{
    uint8_t cmd[] = "AT\r\n";
    uint16_t cmd_len = sizeof(cmd) - 1;
    HAL_GetTick_fake.return_val = 6969;

    memcpy(esp.send_buffer, "halohalo", 8);
    esp.send_length = 8;
    esp.total_send = 4;
    esp.timeout_ms = 1000;
    esp.last_uart_activity_ms = 3000;

    Esp32TaskStatus status = esp32_send_at_command_async(&esp, cmd, cmd_len, spy_at_callback, 500);

    TEST_ASSERT_EQUAL(ESP32_TASK_STARTED, status);
    TEST_ASSERT_EQUAL(ESP32_SENDING, esp.state);

    TEST_ASSERT_EQUAL_UINT8_ARRAY(esp.send_buffer, cmd, cmd_len);
    TEST_ASSERT_EQUAL(cmd_len, esp.send_length);
    TEST_ASSERT_EQUAL(0, esp.total_send);
    TEST_ASSERT_EQUAL(500, esp.timeout_ms);
    TEST_ASSERT_EQUAL(6969, esp.last_uart_activity_ms);
}

void GIVEN_esp_busy_WHEN_esp32_send_at_command_async_called_THEN_ESP32_TASK_BUSY_returned_AND_send_not_started(void)
{
    esp.state = ESP32_SENDING_BIN;
    uint8_t cmd[] = "AT\r\n";
    uint16_t cmd_len = sizeof(cmd) - 1;

    Esp32TaskStatus status = esp32_send_at_command_async(&esp, cmd, cmd_len, spy_at_callback, 500);

    TEST_ASSERT_EQUAL(ESP32_TASK_BUSY, status);
    TEST_ASSERT_EQUAL(ESP32_SENDING_BIN, esp.state);
}

void GIVEN_invalid_inputs_WHEN_esp32_send_binary_async_called_THEN_ESP32_TASK_REJECTED_returned()
{
    Esp32TaskStatus status;
    uint8_t payload[] = "cafebabe";
    uint16_t payload_len = sizeof(payload) - 1;

    // null esp
    status = esp32_send_binary_async(NULL, payload, payload_len, spy_at_callback, 500);
    TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, status);

    // null payload
    status = esp32_send_binary_async(&esp, NULL, payload_len, spy_at_callback, 500);
    TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, status);

    // 0 length
    status = esp32_send_binary_async(&esp, payload, 0, spy_at_callback, 500);
    TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, status);

    // length > max_length
    status = esp32_send_binary_async(&esp, payload, 10000, spy_at_callback, 500);
    TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, status);

    // 0 timeout
    status = esp32_send_binary_async(&esp, payload, payload_len, spy_at_callback, 0);
    TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, status);

    // NULL callback
    status = esp32_send_binary_async(&esp, payload, payload_len, NULL, 500);
    TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, status);
}

void WHEN_esp32_send_binary_async_called_THEN_payload_is_set_AND_transitions_to_ESP32_INIT_BIN_SEND()
{
    uint8_t payload[] = "cafebabe";
    uint16_t payload_len = sizeof(payload) - 1;
    HAL_GetTick_fake.return_val = 6969;

    memcpy(esp.send_buffer, "halohalo", 8);
    esp.send_length = 8;
    esp.total_send = 4;
    esp.timeout_ms = 1000;
    esp.last_uart_activity_ms = 3000;

    Esp32TaskStatus status = esp32_send_binary_async(&esp, payload, payload_len, cpy_at_response, 500);

    uint8_t expected_cipsend[] = "AT+CIPSEND=8\r\n";
    uint16_t expected_cipsend_len = sizeof(expected_cipsend) - 1;

    TEST_ASSERT_EQUAL(ESP32_TASK_STARTED, status);
    TEST_ASSERT_EQUAL(ESP32_INIT_BIN_SEND, esp.state);

    TEST_ASSERT_EQUAL(expected_cipsend_len, esp.cip_send_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_cipsend, esp.cip_send_buffer, expected_cipsend_len);
    TEST_ASSERT_EQUAL(0, esp.cip_total_send);

    TEST_ASSERT_EQUAL(payload_len, esp.send_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(esp.send_buffer, payload, payload_len);
    TEST_ASSERT_EQUAL(0, esp.total_send);
    TEST_ASSERT_EQUAL(500, esp.timeout_ms);
    TEST_ASSERT_EQUAL(6969, esp.last_uart_activity_ms);
}

void GIVEN_esp_busy_WHEN_esp32_send_binary_async_called_THEN_ESP32_TASK_BUSY_returned()
{
    esp.state = ESP32_SENDING_BIN;
    uint8_t payload[] = "cafebabe";
    uint16_t payload_len = sizeof(payload) - 1;

    Esp32TaskStatus status = esp32_send_binary_async(&esp, payload, payload_len, spy_at_callback, 500);
    TEST_ASSERT_EQUAL(ESP32_TASK_BUSY, status);
}

void GIVEN_NULL_pointer_WHEN_esp32_tick_called_THEN_returns_safely_without_crash(void)
{
    esp32_tick(NULL);

    TEST_ASSERT_EQUAL(0, uart_read_fake.call_count);
    TEST_ASSERT_EQUAL(0, uart_write_fake.call_count);
    TEST_ASSERT_EQUAL(0, HAL_GetTick_fake.call_count);
    TEST_ASSERT_EQUAL(0, spy_at_callback_fake.call_count);
    TEST_ASSERT_EQUAL(0, spy_ipd_callback_fake.call_count);
    TEST_ASSERT_EQUAL(0, spy_network_callback_fake.call_count);
}

void GIVEN_uart_has_bytes_WHEN_esp32_tick_called_THEN_reads_uart_AND_updates_activity_timestamp()
{
    uint8_t uart_data[] = "cafebabe";
    for(uint16_t i = 0; i < sizeof(uart_data) - 1; i++) {
        circ_buffer_write(&uart.rx_buffer, uart_data[i]);
    }

    HAL_GetTick_fake.return_val = 1000;
    esp.state = ESP32_IDLE;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);

    uint8_t *read_ptr = uart_read_fake.arg1_val;
    uint16_t read_length = uart_read_fake.arg2_val;

    TEST_ASSERT_EQUAL_PTR(esp.response_buffer, read_ptr);
    TEST_ASSERT_EQUAL(ESP32_MAX_BUFFER_SIZE - 1, read_length);
    TEST_ASSERT_EQUAL(8, esp.response_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(uart_data, esp.response_buffer, sizeof(uart_data));
    TEST_ASSERT_EQUAL(1000, esp.last_uart_activity_ms);
    TEST_ASSERT_EQUAL(0, spy_ipd_callback_fake.call_count);
    TEST_ASSERT_EQUAL(0, spy_network_callback_fake.call_count);
}

void GIVEN_uart_has_bytes_WHEN_esp32_tick_called_THEN_reads_uart_bytes_until_buffer_full()
{
    uint8_t uart_data[] = "cafebabe";
    for(uint16_t i = 0; i < sizeof(uart_data) - 1; i++) {
        circ_buffer_write(&uart.rx_buffer, uart_data[i]);
    }

    HAL_GetTick_fake.return_val = 5000;
    esp.last_uart_activity_ms = 1000;
    esp.state = ESP32_IDLE;
    esp.response_length = 252;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);

    uint8_t *read_ptr = uart_read_fake.arg1_val;
    uint16_t read_length = uart_read_fake.arg2_val;

    TEST_ASSERT_EQUAL_PTR(&esp.response_buffer[252], read_ptr);
    TEST_ASSERT_EQUAL(3, read_length);
    TEST_ASSERT_EQUAL(255, esp.response_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(uart_data, &esp.response_buffer[252], 3);
    TEST_ASSERT_EQUAL(5000, esp.last_uart_activity_ms);
    TEST_ASSERT_EQUAL(0, spy_ipd_callback_fake.call_count);
    TEST_ASSERT_EQUAL(0, spy_network_callback_fake.call_count);
}

void GIVEN_uart_has_ipd_msg_bytes_WHEN_esp32_tick_called_THEN_ipd_consumed_AND_callback_invoked()
{
    uint8_t uart_data[] = "+IPD,4:data";
    for(uint16_t i = 0; i < sizeof(uart_data) - 1; i++) {
        circ_buffer_write(&uart.rx_buffer, uart_data[i]);
    }

    HAL_GetTick_fake.return_val = 5000;
    esp.last_uart_activity_ms = 1000;
    esp.state = ESP32_IDLE;
    memcpy(esp.response_buffer, "cafebabe", 9);
    esp.response_length = 8;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);

    uint8_t *read_ptr = uart_read_fake.arg1_val;
    uint16_t read_length = uart_read_fake.arg2_val;

    TEST_ASSERT_EQUAL_PTR(&esp.response_buffer[8], read_ptr);
    TEST_ASSERT_EQUAL(247, read_length);
    TEST_ASSERT_EQUAL(8, esp.response_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY("cafebabe", esp.response_buffer, esp.response_length);
    TEST_ASSERT_EQUAL(5000, esp.last_uart_activity_ms);
    TEST_ASSERT_EQUAL(1, spy_ipd_callback_fake.call_count);
    TEST_ASSERT_EQUAL(0, spy_network_callback_fake.call_count);

    uint8_t expected_data[] = "data";
    uint16_t actual_ipd_data_length = spy_ipd_callback_fake.arg1_val;
    TEST_ASSERT_EQUAL(4, actual_ipd_data_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_data, ipd_data, 4);
    TEST_ASSERT_EQUAL_PTR(&uart, spy_ipd_callback_fake.arg2_val);
}

void GIVEN_uart_has_network_msg_bytes_WHEN_esp32_tick_called_THEN_network_event_consumed_AND_callback_fired()
{
    uint8_t uart_data[] = "CLOSED\r\n";
    for(uint16_t i = 0; i < sizeof(uart_data) - 1; i++) {
        circ_buffer_write(&uart.rx_buffer, uart_data[i]);
    }

    HAL_GetTick_fake.return_val = 5000;
    esp.last_uart_activity_ms = 1000;
    esp.state = ESP32_IDLE;
    memcpy(esp.response_buffer, "cafebabe", 9);
    esp.response_length = 8;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);

    uint8_t *read_ptr = uart_read_fake.arg1_val;
    uint16_t read_length = uart_read_fake.arg2_val;

    TEST_ASSERT_EQUAL_PTR(&esp.response_buffer[8], read_ptr);
    TEST_ASSERT_EQUAL(247, read_length);
    TEST_ASSERT_EQUAL(8, esp.response_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY("cafebabe", esp.response_buffer, esp.response_length);
    TEST_ASSERT_EQUAL(5000, esp.last_uart_activity_ms);
    TEST_ASSERT_EQUAL(0, spy_ipd_callback_fake.call_count);
    TEST_ASSERT_EQUAL(1, spy_network_callback_fake.call_count);

    TEST_ASSERT_EQUAL(ESP32_TCP_DISCONNECTED, spy_network_callback_fake.arg0_val);
    TEST_ASSERT_EQUAL_PTR(&uart, spy_network_callback_fake.arg1_val);
}

void GIVEN_uart_has_multiple_events_WHEN_esp32_tick_called_THEN_all_events_consumed_AND_callback_fired()
{
    uint8_t uart_data[] = "+IPD,4:dataOK\r\nCLOSED\r\n";
    for(uint16_t i = 0; i < sizeof(uart_data) - 1; i++) {
        circ_buffer_write(&uart.rx_buffer, uart_data[i]);
    }

    HAL_GetTick_fake.return_val = 5000;
    esp.last_uart_activity_ms = 1000;
    esp.state = ESP32_IDLE;
    memcpy(esp.response_buffer, "cafebabe", 9);
    esp.response_length = 8;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);

    uint8_t *read_ptr = uart_read_fake.arg1_val;
    uint16_t read_length = uart_read_fake.arg2_val;

    TEST_ASSERT_EQUAL_PTR(&esp.response_buffer[8], read_ptr);
    TEST_ASSERT_EQUAL(247, read_length);
    TEST_ASSERT_EQUAL(12, esp.response_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY("cafebabeOK\r\n", esp.response_buffer, esp.response_length);
    TEST_ASSERT_EQUAL(5000, esp.last_uart_activity_ms);
    TEST_ASSERT_EQUAL(1, spy_ipd_callback_fake.call_count);
    TEST_ASSERT_EQUAL(1, spy_network_callback_fake.call_count);

    //ipd_callback checks
    uint8_t expected_data[] = "data";
    uint16_t actual_ipd_data_length = spy_ipd_callback_fake.arg1_val;
    TEST_ASSERT_EQUAL(4, actual_ipd_data_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_data, ipd_data, 4);
    TEST_ASSERT_EQUAL_PTR(&uart, spy_ipd_callback_fake.arg2_val);

    //at_callback checks
    TEST_ASSERT_EQUAL(ESP32_TCP_DISCONNECTED, spy_network_callback_fake.arg0_val);
    TEST_ASSERT_EQUAL_PTR(&uart, spy_network_callback_fake.arg1_val);
}

void GIVEN_ipd_callback_is_NULL_WHEN_esp32_tick_called_AND_ipd_received_THEN_ipd_consumed_safely_without_crash(void)
{
    uint8_t uart_data[] = "+IPD,4:test";
    for(uint16_t i = 0; i < sizeof(uart_data) - 1; i++) {
        circ_buffer_write(&uart.rx_buffer, uart_data[i]);
    }

    HAL_GetTick_fake.return_val = 2000;
    esp.state = ESP32_IDLE;
    esp.ipd_callback = NULL; // Explicitly NULL callback

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);
    TEST_ASSERT_EQUAL(0, esp.response_length);
    TEST_ASSERT_EQUAL('\0', esp.response_buffer[0]);
    TEST_ASSERT_EQUAL(0, spy_ipd_callback_fake.call_count);
    TEST_ASSERT_EQUAL(2000, esp.last_uart_activity_ms);
}

void GIVEN_uart_has_ipd_surrounded_by_other_bytes_WHEN_esp32_tick_called_THEN_only_ipd_removed_AND_surrounding_bytes_preserved(void)
{
    // Existing data before tick
    memcpy(esp.response_buffer, "PRE_", 4);
    esp.response_length = 4;

    // Stream "+IPD,4:dataPOST"
    uint8_t uart_data[] = "+IPD,4:dataPOST";
    for(uint16_t i = 0; i < sizeof(uart_data) - 1; i++) {
        circ_buffer_write(&uart.rx_buffer, uart_data[i]);
    }

    HAL_GetTick_fake.return_val = 3000;
    esp.state = ESP32_IDLE;
    esp.context = (void *)0x4321;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);

    // "+IPD,4:data" (11 bytes) consumed; "PRE_" (4 bytes) + "POST" (4 bytes) remains
    TEST_ASSERT_EQUAL(8, esp.response_length);
    TEST_ASSERT_EQUAL_STRING_LEN("PRE_POST", (char *)esp.response_buffer, 8);
    TEST_ASSERT_EQUAL('\0', esp.response_buffer[8]);

    // Callback verification
    TEST_ASSERT_EQUAL(1, spy_ipd_callback_fake.call_count);
    TEST_ASSERT_EQUAL(4, spy_ipd_callback_fake.arg1_val);
    TEST_ASSERT_EQUAL_UINT8_ARRAY("data", ipd_data, 4);
    TEST_ASSERT_EQUAL_PTR((void *)0x4321, spy_ipd_callback_fake.arg2_val);
}

void GIVEN_uart_has_consecutive_ipd_messages_WHEN_esp32_tick_called_THEN_all_ipds_consumed_in_order(void)
{
    uint8_t uart_data[] = "+IPD,3:foo+IPD,3:bar";
    for(uint16_t i = 0; i < sizeof(uart_data) - 1; i++) {
        circ_buffer_write(&uart.rx_buffer, uart_data[i]);
    }

    HAL_GetTick_fake.return_val = 3000;
    esp.state = ESP32_IDLE;
    esp.context = (void *)0x5555;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);
    TEST_ASSERT_EQUAL(0, esp.response_length);
    TEST_ASSERT_EQUAL(2, spy_ipd_callback_fake.call_count);

    // First IPD
    TEST_ASSERT_EQUAL(3, spy_ipd_callback_fake.arg1_history[0]);
    TEST_ASSERT_EQUAL_PTR((void *)0x5555, spy_ipd_callback_fake.arg2_history[0]);

    // Second IPD (ipd_data captures the last copy)
    TEST_ASSERT_EQUAL(3, spy_ipd_callback_fake.arg1_history[1]);
    TEST_ASSERT_EQUAL_PTR((void *)0x5555, spy_ipd_callback_fake.arg2_history[1]);
    TEST_ASSERT_EQUAL_UINT8_ARRAY("bar", ipd_data, 3);
}

void GIVEN_uart_has_wifi_disconnect_msg_WHEN_esp32_tick_called_THEN_event_consumed_AND_network_callback_fired(void)
{
    uint8_t uart_data[] = "WIFI DISCONNECT\r\n";
    for(uint16_t i = 0; i < sizeof(uart_data) - 1; i++) {
        circ_buffer_write(&uart.rx_buffer, uart_data[i]);
    }

    HAL_GetTick_fake.return_val = 5000;
    esp.last_uart_activity_ms = 1000;
    esp.state = ESP32_IDLE;
    esp.context = (void *)0x1111;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);
    TEST_ASSERT_EQUAL(0, esp.response_length);
    TEST_ASSERT_EQUAL('\0', esp.response_buffer[0]);
    TEST_ASSERT_EQUAL(5000, esp.last_uart_activity_ms);

    TEST_ASSERT_EQUAL(1, spy_network_callback_fake.call_count);
    TEST_ASSERT_EQUAL(ESP32_WIFI_DISCONNECTED, spy_network_callback_fake.arg0_val);
    TEST_ASSERT_EQUAL_PTR((void *)0x1111, spy_network_callback_fake.arg1_val);
}

void GIVEN_uart_has_wifi_got_ip_msg_WHEN_esp32_tick_called_THEN_event_consumed_AND_network_callback_fired(void)
{
    uint8_t uart_data[] = "WIFI GOT IP\r\n";
    for(uint16_t i = 0; i < sizeof(uart_data) - 1; i++) {
        circ_buffer_write(&uart.rx_buffer, uart_data[i]);
    }

    HAL_GetTick_fake.return_val = 5000;
    esp.last_uart_activity_ms = 1000;
    esp.state = ESP32_IDLE;
    esp.context = (void *)0x2222;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);
    TEST_ASSERT_EQUAL(0, esp.response_length);
    TEST_ASSERT_EQUAL('\0', esp.response_buffer[0]);
    TEST_ASSERT_EQUAL(5000, esp.last_uart_activity_ms);

    TEST_ASSERT_EQUAL(1, spy_network_callback_fake.call_count);
    TEST_ASSERT_EQUAL(ESP32_WIFI_CONNECTED, spy_network_callback_fake.arg0_val);
    TEST_ASSERT_EQUAL_PTR((void *)0x2222, spy_network_callback_fake.arg1_val);
}

void GIVEN_uart_has_tcp_connected_msg_WHEN_esp32_tick_called_THEN_event_consumed_AND_network_callback_fired(void)
{
    uint8_t uart_data[] = "CONNECT\r\n";
    for(uint16_t i = 0; i < sizeof(uart_data) - 1; i++) {
        circ_buffer_write(&uart.rx_buffer, uart_data[i]);
    }

    HAL_GetTick_fake.return_val = 5000;
    esp.last_uart_activity_ms = 1000;
    esp.state = ESP32_IDLE;
    esp.context = (void *)0x3333;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);
    TEST_ASSERT_EQUAL(0, esp.response_length);
    TEST_ASSERT_EQUAL('\0', esp.response_buffer[0]);
    TEST_ASSERT_EQUAL(5000, esp.last_uart_activity_ms);

    TEST_ASSERT_EQUAL(1, spy_network_callback_fake.call_count);
    TEST_ASSERT_EQUAL(ESP32_TCP_CONNECTED, spy_network_callback_fake.arg0_val);
    TEST_ASSERT_EQUAL_PTR((void *)0x3333, spy_network_callback_fake.arg1_val);
}

void GIVEN_uart_has_wifi_connected_msg_WHEN_esp32_tick_called_THEN_event_consumed_AND_callback_not_fired(void)
{
    uint8_t uart_data[] = "WIFI CONNECTED\r\n";
    for(uint16_t i = 0; i < sizeof(uart_data) - 1; i++) {
        circ_buffer_write(&uart.rx_buffer, uart_data[i]);
    }

    HAL_GetTick_fake.return_val = 5000;
    esp.last_uart_activity_ms = 1000;
    esp.state = ESP32_IDLE;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);
    TEST_ASSERT_EQUAL(0, esp.response_length);
    TEST_ASSERT_EQUAL('\0', esp.response_buffer[0]);
    TEST_ASSERT_EQUAL(5000, esp.last_uart_activity_ms);

    TEST_ASSERT_EQUAL(0, spy_network_callback_fake.call_count);
}

void GIVEN_network_callback_is_NULL_WHEN_esp32_tick_called_AND_network_event_received_THEN_event_consumed_safely_without_crash(void)
{
    uint8_t uart_data[] = "CLOSED\r\n";
    for(uint16_t i = 0; i < sizeof(uart_data) - 1; i++) {
        circ_buffer_write(&uart.rx_buffer, uart_data[i]);
    }

    HAL_GetTick_fake.return_val = 5000;
    esp.last_uart_activity_ms = 1000;
    esp.state = ESP32_IDLE;
    esp.network_callback = NULL;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);
    TEST_ASSERT_EQUAL(0, esp.response_length);
    TEST_ASSERT_EQUAL('\0', esp.response_buffer[0]);
    TEST_ASSERT_EQUAL(5000, esp.last_uart_activity_ms);
    TEST_ASSERT_EQUAL(0, spy_network_callback_fake.call_count);
}

void GIVEN_ESP32_IDLE_state_WHEN_esp32_tick_called_THEN_nothing_happens(void)
{
    esp.state = ESP32_IDLE;

    HAL_GetTick_fake.return_val = 1000;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);
    TEST_ASSERT_EQUAL(0, uart_write_fake.call_count);
    TEST_ASSERT_EQUAL(0, spy_at_callback_fake.call_count);
    TEST_ASSERT_EQUAL(0, spy_ipd_callback_fake.call_count);
    TEST_ASSERT_EQUAL(0, spy_network_callback_fake.call_count);
}

void GIVEN_ESP32_SENDING_state_WHEN_esp32_tick_called_AND_whole_msg_written_THEN_transitions_to_ESP32_RECEIVING_AND_last_activity_updated(void)
{
    uint8_t cmd[] = "AT\r\n";
    uint16_t cmd_len = sizeof(cmd) - 1;

    memcpy(esp.send_buffer, cmd, cmd_len);
    esp.send_length = cmd_len;
    esp.total_send = 0;
    esp.state = ESP32_SENDING;
    esp.last_uart_activity_ms = 1000;
    esp.timeout_ms = 5000;
    esp.at_callback = spy_at_callback;

    HAL_GetTick_fake.return_val = 2500;
    uart_write_fake.return_val = cmd_len;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_RECEIVING, esp.state);
    TEST_ASSERT_EQUAL(cmd_len, esp.total_send);
    TEST_ASSERT_EQUAL(2500, esp.last_uart_activity_ms);
    TEST_ASSERT_EQUAL(1, uart_write_fake.call_count);

    const uint8_t *uart_data = uart_write_fake.arg1_val;
    uint16_t uart_data_write = uart_write_fake.arg2_val;
    TEST_ASSERT_EQUAL_UINT8_ARRAY(cmd, uart_data, 4);
    TEST_ASSERT_EQUAL(4, uart_data_write);

    TEST_ASSERT_EQUAL(0, spy_at_callback_fake.call_count);
}

void GIVEN_ESP32_SENDING_state_WHEN_esp32_tick_called_AND_no_bytes_written_AND_timeout_reached_THEN_at_callback_triggered_with_timeout(void)
{
    uint8_t cmd[] = "AT\r\n";
    uint16_t cmd_len = sizeof(cmd);

    memcpy(esp.send_buffer, cmd, cmd_len);
    esp.send_length = cmd_len;
    esp.total_send = 0;
    esp.state = ESP32_SENDING;
    esp.last_uart_activity_ms = 1000;
    esp.timeout_ms = 5000;
    esp.context = (void *)0xABCD;
    esp.at_callback = spy_at_callback;

    HAL_GetTick_fake.return_val = 6001; // 6001 - 1000 > 5000 (timeout hit)
    uart_write_fake.return_val = 0;     // write failed / UART buffer full

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);
    TEST_ASSERT_EQUAL(0, esp.response_length);

    TEST_ASSERT_EQUAL(1, spy_at_callback_fake.call_count);
    TEST_ASSERT_EQUAL(ESP32_TIMEOUT, spy_at_callback_fake.arg0_val);
    TEST_ASSERT_NULL(spy_at_callback_fake.arg1_val);
    TEST_ASSERT_EQUAL(0, spy_at_callback_fake.arg2_val);
    TEST_ASSERT_EQUAL_PTR((void *)0xABCD, spy_at_callback_fake.arg3_val);
}

void GIVEN_ESP32_SENDING_state_WHEN_esp32_tick_called_AND_no_bytes_written_AND_timeout_not_reached_THEN_at_callback_not_triggered(void)
{
    uint8_t cmd[] = "AT\r\n";
    uint16_t cmd_len = sizeof(cmd) - 1;

    memcpy(esp.send_buffer, cmd, cmd_len);
    esp.send_length = cmd_len;
    esp.total_send = 0;
    esp.state = ESP32_SENDING;
    esp.last_uart_activity_ms = 1000;
    esp.timeout_ms = 5000;
    esp.at_callback = spy_at_callback;

    HAL_GetTick_fake.return_val = 4000; // 4000 - 1000 <= 5000 (still within timeout)
    uart_write_fake.return_val = 0;     // write failed / UART buffer full

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_SENDING, esp.state);
    TEST_ASSERT_EQUAL(0, esp.total_send);
    TEST_ASSERT_EQUAL(1000, esp.last_uart_activity_ms); // Timestamp not updated when 0 written
    TEST_ASSERT_EQUAL(0, spy_at_callback_fake.call_count);
}

void GIVEN_ESP32_SENDING_state_WHEN_esp32_tick_called_across_multiple_steps_THEN_offsets_and_lengths_tracked_AND_transitions_to_ESP32_RECEIVING(void)
{
    uint8_t cmd[] = "AT+RESTORE\r\n";
    uint16_t cmd_len = sizeof(cmd) - 1; // 12 bytes

    memcpy(esp.send_buffer, cmd, cmd_len);
    esp.send_length = cmd_len;
    esp.total_send = 0;
    esp.state = ESP32_SENDING;
    esp.last_uart_activity_ms = 1000;
    esp.timeout_ms = 5000;
    esp.at_callback = spy_at_callback;

    // --- Tick 1: partial write of 4 bytes ---
    HAL_GetTick_fake.return_val = 1500;
    uart_write_fake.return_val = 4;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_SENDING, esp.state);
    TEST_ASSERT_EQUAL(4, esp.total_send);
    TEST_ASSERT_EQUAL(1500, esp.last_uart_activity_ms);
    TEST_ASSERT_EQUAL(1, uart_write_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(esp.send_buffer, uart_write_fake.arg1_history[0]);
    TEST_ASSERT_EQUAL(12, uart_write_fake.arg2_history[0]);

    // --- Tick 2: write remaining 8 bytes ---
    HAL_GetTick_fake.return_val = 1800;
    uart_write_fake.return_val = 8;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_RECEIVING, esp.state);
    TEST_ASSERT_EQUAL(12, esp.total_send);
    TEST_ASSERT_EQUAL(1800, esp.last_uart_activity_ms);
    TEST_ASSERT_EQUAL(2, uart_write_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(esp.send_buffer + 4, uart_write_fake.arg1_history[1]);
    TEST_ASSERT_EQUAL(8, uart_write_fake.arg2_history[1]);
    TEST_ASSERT_EQUAL(0, spy_at_callback_fake.call_count);
}

void GIVEN_ESP32_RECEIVING_state_WHEN_esp32_tick_called_AND_at_response_parsed_THEN_transitions_to_ESP32_IDLE_AND_response_consumed(void)
{
    // Write "OK\r\n" into RX ring buffer so uart_read reads it during tick
    uint8_t at_ok[] = "OK\r\n";
    for(uint16_t i = 0; i < sizeof(at_ok) - 1; i++) {
        circ_buffer_write(&uart.rx_buffer, at_ok[i]);
    }

    esp.state = ESP32_RECEIVING;
    esp.last_uart_activity_ms = 1000;
    esp.timeout_ms = 5000;
    esp.context = (void *)0x1234;
    esp.response_length = 0;
    esp.at_callback = spy_at_callback;

    HAL_GetTick_fake.return_val = 2000;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);
    TEST_ASSERT_EQUAL(0, esp.response_length);
    TEST_ASSERT_EQUAL(2000, esp.last_uart_activity_ms);

    //spy_at_callback parameters
    TEST_ASSERT_EQUAL(1, spy_at_callback_fake.call_count);
    TEST_ASSERT_EQUAL(ESP32_OK, spy_at_callback_fake.arg0_val);
    TEST_ASSERT_NOT_NULL(spy_at_callback_fake.arg1_val);
    TEST_ASSERT_EQUAL(4, spy_at_callback_fake.arg2_val);
    TEST_ASSERT_EQUAL_PTR((void *)0x1234, spy_at_callback_fake.arg3_val);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(at_ok, at_response, 4);

    //uart_read parameters
    TEST_ASSERT_EQUAL_PTR(esp.response_buffer, uart_read_fake.arg1_val);
    TEST_ASSERT_EQUAL(ESP32_MAX_BUFFER_SIZE - 1, uart_read_fake.arg2_val);
}

void GIVEN_ESP32_RECEIVING_state_WHEN_esp32_tick_called_AND_at_response_not_parsed_THEN_state_stays_the_same(void)
{
    //partial response
    uint8_t partial[] = "O";
    circ_buffer_write(&uart.rx_buffer, partial[0]);

    esp.state = ESP32_RECEIVING;
    esp.last_uart_activity_ms = 1000;
    esp.timeout_ms = 5000;
    esp.response_length = 0;
    esp.at_callback = spy_at_callback;

    HAL_GetTick_fake.return_val = 2000;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_RECEIVING, esp.state);
    TEST_ASSERT_EQUAL(1, esp.response_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY("O", esp.response_buffer, 1);
    TEST_ASSERT_EQUAL(2000, esp.last_uart_activity_ms);
    TEST_ASSERT_EQUAL(0, spy_at_callback_fake.call_count);
}

void GIVEN_ESP32_RECEIVING_state_WHEN_esp32_tick_called_AND_response_buffer_overflow_THEN_response_buffer_resets_AND_at_callback_fired(void)
{
    //prefill buffer to max
    memset(esp.response_buffer, 'A', ESP32_MAX_BUFFER_SIZE - 1);
    esp.response_length = ESP32_MAX_BUFFER_SIZE - 1;

    //single byte unread that will cause overflow
    circ_buffer_write(&uart.rx_buffer, 'B');

    esp.state = ESP32_RECEIVING;
    esp.last_uart_activity_ms = 1000;
    esp.timeout_ms = 5000;
    esp.context = (void *)0x5678;
    esp.at_callback = spy_at_callback;

    HAL_GetTick_fake.return_val = 2000;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);
    TEST_ASSERT_EQUAL(0, esp.response_length);
    TEST_ASSERT_EQUAL(1, uart_flush_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(&uart, uart_flush_fake.arg0_val);

    //at_callback checks
    TEST_ASSERT_EQUAL(1, spy_at_callback_fake.call_count);
    TEST_ASSERT_EQUAL(ESP32_OVERFLOW, spy_at_callback_fake.arg0_val);
    TEST_ASSERT_NULL(spy_at_callback_fake.arg1_val);
    TEST_ASSERT_EQUAL(0, spy_at_callback_fake.arg2_val);
    TEST_ASSERT_EQUAL_PTR((void *)0x5678, spy_at_callback_fake.arg3_val);
}

void GIVEN_ESP32_RECEIVING_state_WHEN_esp32_tick_called_AND_bytes_not_read_AND_timeout_not_reached_THEN_state_stays_the_same(void)
{
    // no bytes available in uart
    esp.state = ESP32_RECEIVING;
    esp.last_uart_activity_ms = 1000;
    esp.timeout_ms = 5000;
    esp.response_length = 3;
    esp.at_callback = spy_at_callback;
    memcpy(esp.response_buffer, "XYZ", 3);

    HAL_GetTick_fake.return_val = 4000; // 4000 - 1000 <= 5000

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_RECEIVING, esp.state);
    TEST_ASSERT_EQUAL(3, esp.response_length);
    TEST_ASSERT_EQUAL(1000, esp.last_uart_activity_ms);
    TEST_ASSERT_EQUAL(0, spy_at_callback_fake.call_count);
}

void GIVEN_ESP32_RECEIVING_state_WHEN_esp32_tick_called_AND_bytes_not_read_AND_timeout_reached_THEN_response_buffer_resest_AND_at_callback_fired(void)
{
    // no bytes available in uart
    esp.state = ESP32_RECEIVING;
    esp.last_uart_activity_ms = 1000;
    esp.timeout_ms = 5000;
    esp.context = (void *)0xDEAD;
    esp.response_length = 5;
    esp.at_callback = spy_at_callback;
    memcpy(esp.response_buffer, "HELLO", 5);

    HAL_GetTick_fake.return_val = 6001; // 6001 - 1000 > 5000

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);
    TEST_ASSERT_EQUAL(0, esp.response_length);

    // at_callback checks
    TEST_ASSERT_EQUAL(1, spy_at_callback_fake.call_count);
    TEST_ASSERT_EQUAL(ESP32_TIMEOUT, spy_at_callback_fake.arg0_val);
    TEST_ASSERT_NULL(spy_at_callback_fake.arg1_val);
    TEST_ASSERT_EQUAL(0, spy_at_callback_fake.arg2_val);
    TEST_ASSERT_EQUAL_PTR((void *)0xDEAD, spy_at_callback_fake.arg3_val);
}

void GIVEN_ESP32_RECEIVING_state_WHEN_buffer_reaches_max_AND_response_valid_THEN_response_parsed_successfully(void)
{
    // Fill buffer such that appending "OK\r\n" hits exactly ESP32_MAX_BUFFER_SIZE - 1
    uint16_t prefix_len = 251;
    memset(esp.response_buffer, 'X', prefix_len);
    esp.response_length = prefix_len;

    uint8_t ok_bytes[] = "OK\r\n";
    for(uint16_t i = 0; i < 4; i++) {
        circ_buffer_write(&uart.rx_buffer, ok_bytes[i]);
    }

    esp.state = ESP32_RECEIVING;
    esp.last_uart_activity_ms = 1000;
    esp.timeout_ms = 5000;
    esp.at_callback = spy_at_callback;
    esp.context = (void *)0x1234;

    HAL_GetTick_fake.return_val = 2000;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);
    TEST_ASSERT_EQUAL(1, spy_at_callback_fake.call_count);
    TEST_ASSERT_EQUAL(ESP32_OK, spy_at_callback_fake.arg0_val);
}

void GIVEN_ESP32_RECEIVING_state_WHEN_buffer_reaches_max_AND_response_unparseable_THEN_overflow_fired(void)
{
    memset(esp.response_buffer, 'A', 254);
    esp.response_length = 254;

    circ_buffer_write(&uart.rx_buffer, 'B');

    esp.state = ESP32_RECEIVING;
    esp.last_uart_activity_ms = 1000;
    esp.timeout_ms = 5000;
    esp.at_callback = spy_at_callback;
    esp.context = (void *)0x5678;

    HAL_GetTick_fake.return_val = 2000;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);
    TEST_ASSERT_EQUAL(0, esp.response_length);
    TEST_ASSERT_EQUAL(1, uart_flush_fake.call_count);
    TEST_ASSERT_EQUAL(1, spy_at_callback_fake.call_count);
    TEST_ASSERT_EQUAL(ESP32_OVERFLOW, spy_at_callback_fake.arg0_val);
}

void GIVEN_ESP32_INIT_BIN_SEND_state_WHEN_esp32_tick_called_AND_whole_cip_cmd_written_THEN_transitions_to_ESP32_WAITING_FOR_PROMPT_AND_last_activity_updated(void)
{
    uint8_t cip_cmd[] = "AT+CIPSEND=10\r\n";
    uint16_t cip_len = sizeof(cip_cmd) - 1;

    memcpy(esp.cip_send_buffer, cip_cmd, cip_len);
    esp.cip_send_length = cip_len;
    esp.cip_total_send = 0;
    esp.state = ESP32_INIT_BIN_SEND;
    esp.last_uart_activity_ms = 1000;
    esp.timeout_ms = 5000;
    esp.at_callback = spy_at_callback;

    HAL_GetTick_fake.return_val = 2500;
    uart_write_fake.return_val = cip_len;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_WAITING_FOR_PROMPT, esp.state);
    TEST_ASSERT_EQUAL(cip_len, esp.cip_total_send);
    TEST_ASSERT_EQUAL(2500, esp.last_uart_activity_ms);
    TEST_ASSERT_EQUAL(1, uart_write_fake.call_count);

    // Verify uart_write parameters
    const uint8_t *written_ptr = uart_write_fake.arg1_val;
    uint16_t written_len = uart_write_fake.arg2_val;
    TEST_ASSERT_EQUAL_PTR(esp.cip_send_buffer, written_ptr);
    TEST_ASSERT_EQUAL(cip_len, written_len);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(cip_cmd, written_ptr, cip_len);

    TEST_ASSERT_EQUAL(0, spy_at_callback_fake.call_count);
}

void GIVEN_ESP32_INIT_BIN_SEND_state_WHEN_esp32_tick_called_AND_part_of_cip_cmd_written_THEN_state_stays_the_same_AND_progress_tracked(void)
{
    uint8_t cip_cmd[] = "AT+CIPSEND=10\r\n";
    uint16_t cip_len = sizeof(cip_cmd) - 1;

    memcpy(esp.cip_send_buffer, cip_cmd, cip_len);
    esp.cip_send_length = cip_len;
    esp.cip_total_send = 0;
    esp.state = ESP32_INIT_BIN_SEND;
    esp.last_uart_activity_ms = 1000;
    esp.timeout_ms = 5000;
    esp.at_callback = spy_at_callback;

    HAL_GetTick_fake.return_val = 2500;
    uart_write_fake.return_val = 5; // Partial write

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_INIT_BIN_SEND, esp.state);
    TEST_ASSERT_EQUAL(5, esp.cip_total_send);
    TEST_ASSERT_EQUAL(2500, esp.last_uart_activity_ms);
    TEST_ASSERT_EQUAL(1, uart_write_fake.call_count);

    TEST_ASSERT_EQUAL_PTR(esp.cip_send_buffer, uart_write_fake.arg1_val);
    TEST_ASSERT_EQUAL(cip_len, uart_write_fake.arg2_val);

    TEST_ASSERT_EQUAL(0, spy_at_callback_fake.call_count);
}

void GIVEN_ESP32_INIT_BIN_SEND_state_WHEN_esp32_tick_called_AND_no_bytes_written_AND_timeout_reached_THEN_at_callback_triggered_with_timeout(void)
{
    uint8_t cip_cmd[] = "AT+CIPSEND=10\r\n";
    uint16_t cip_len = sizeof(cip_cmd) - 1;

    memcpy(esp.cip_send_buffer, cip_cmd, cip_len);
    esp.cip_send_length = cip_len;
    esp.cip_total_send = 0;
    esp.state = ESP32_INIT_BIN_SEND;
    esp.last_uart_activity_ms = 1000;
    esp.timeout_ms = 5000;
    esp.at_callback = spy_at_callback;
    esp.context = (void *)0xABCD;

    HAL_GetTick_fake.return_val = 6001; // 6001 - 1000 > 5000 (timeout expired)
    uart_write_fake.return_val = 0;     // No bytes written

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);
    TEST_ASSERT_EQUAL(0, esp.response_length);
    TEST_ASSERT_EQUAL(1, spy_at_callback_fake.call_count);
    TEST_ASSERT_EQUAL(ESP32_TIMEOUT, spy_at_callback_fake.arg0_val);
    TEST_ASSERT_NULL(spy_at_callback_fake.arg1_val);
    TEST_ASSERT_EQUAL(0, spy_at_callback_fake.arg2_val);
    TEST_ASSERT_EQUAL_PTR((void *)0xABCD, spy_at_callback_fake.arg3_val);
}

void GIVEN_ESP32_INIT_BIN_SEND_state_WHEN_esp32_tick_called_AND_no_bytes_written_AND_timeout_not_reached_THEN_at_callback_not_triggered(void)
{
    uint8_t cip_cmd[] = "AT+CIPSEND=10\r\n";
    uint16_t cip_len = sizeof(cip_cmd) - 1;

    memcpy(esp.cip_send_buffer, cip_cmd, cip_len);
    esp.cip_send_length = cip_len;
    esp.cip_total_send = 0;
    esp.state = ESP32_INIT_BIN_SEND;
    esp.last_uart_activity_ms = 1000;
    esp.timeout_ms = 5000;
    esp.at_callback = spy_at_callback;

    HAL_GetTick_fake.return_val = 4000; // 4000 - 1000 <= 5000
    uart_write_fake.return_val = 0;     // No bytes written

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_INIT_BIN_SEND, esp.state);
    TEST_ASSERT_EQUAL(0, esp.cip_total_send);
    TEST_ASSERT_EQUAL(1000, esp.last_uart_activity_ms); // Timestamp unchanged on 0 bytes written
    TEST_ASSERT_EQUAL(0, spy_at_callback_fake.call_count);
}

void GIVEN_ESP32_INIT_BIN_SEND_state_WHEN_esp32_tick_called_across_multiple_steps_THEN_offsets_and_lengths_tracked_AND_transitions_to_ESP32_WAITING_FOR_PROMPT(void)
{
    uint8_t cip_cmd[] = "AT+CIPSEND=128\r\n";
    uint16_t cip_len = sizeof(cip_cmd) - 1; // 16 bytes

    memcpy(esp.cip_send_buffer, cip_cmd, cip_len);
    esp.cip_send_length = cip_len;
    esp.cip_total_send = 0;
    esp.state = ESP32_INIT_BIN_SEND;
    esp.last_uart_activity_ms = 1000;
    esp.timeout_ms = 5000;
    esp.at_callback = spy_at_callback;

    // --- Tick 1: partial write of 6 bytes ---
    HAL_GetTick_fake.return_val = 1200;
    uart_write_fake.return_val = 6;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_INIT_BIN_SEND, esp.state);
    TEST_ASSERT_EQUAL(6, esp.cip_total_send);
    TEST_ASSERT_EQUAL(1200, esp.last_uart_activity_ms);
    TEST_ASSERT_EQUAL(1, uart_write_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(esp.cip_send_buffer, uart_write_fake.arg1_history[0]);
    TEST_ASSERT_EQUAL(16, uart_write_fake.arg2_history[0]);

    // --- Tick 2: write remaining 10 bytes ---
    HAL_GetTick_fake.return_val = 1400;
    uart_write_fake.return_val = 10;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_WAITING_FOR_PROMPT, esp.state);
    TEST_ASSERT_EQUAL(16, esp.cip_total_send);
    TEST_ASSERT_EQUAL(1400, esp.last_uart_activity_ms);
    TEST_ASSERT_EQUAL(2, uart_write_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(esp.cip_send_buffer + 6, uart_write_fake.arg1_history[1]);
    TEST_ASSERT_EQUAL(10, uart_write_fake.arg2_history[1]);
    TEST_ASSERT_EQUAL(0, spy_at_callback_fake.call_count);
}

void GIVEN_ESP32_WAITING_FOR_PROMPT_state_WHEN_esp32_tick_called_AND_prompt_received_THEN_transitions_to_ESP32_SENDING_BIN_AND_response_consumed(void)
{
    uint8_t prompt_data[] = "OK\r\n\r\n>";
    for(uint16_t i = 0; i < sizeof(prompt_data) - 1; i++) {
        circ_buffer_write(&uart.rx_buffer, prompt_data[i]);
    }

    esp.state = ESP32_WAITING_FOR_PROMPT;
    esp.last_uart_activity_ms = 1000;
    esp.timeout_ms = 5000;
    esp.at_callback = spy_at_callback;
    esp.context = (void *)0x1234;
    esp.response_length = 0;

    HAL_GetTick_fake.return_val = 2000;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_SENDING_BIN, esp.state);
    TEST_ASSERT_EQUAL(0, esp.response_length);
    TEST_ASSERT_EQUAL(2000, esp.last_uart_activity_ms);
    TEST_ASSERT_EQUAL(0, spy_at_callback_fake.call_count);

    TEST_ASSERT_EQUAL_PTR(esp.response_buffer, uart_read_fake.arg1_val);
    TEST_ASSERT_EQUAL(ESP32_MAX_BUFFER_SIZE - 1, uart_read_fake.arg2_val);
}

void GIVEN_ESP32_WAITING_FOR_PROMPT_state_WHEN_esp32_tick_called_AND_error_received_THEN_transitions_to_ESP32_IDLE_AND_at_callback_fired_with_error(void)
{
    uint8_t err_data[] = "ERROR\r\n";
    for(uint16_t i = 0; i < sizeof(err_data) - 1; i++) {
        circ_buffer_write(&uart.rx_buffer, err_data[i]);
    }

    esp.state = ESP32_WAITING_FOR_PROMPT;
    esp.last_uart_activity_ms = 1000;
    esp.timeout_ms = 5000;
    esp.at_callback = spy_at_callback;
    esp.context = (void *)0x1234;
    esp.response_length = 0;

    HAL_GetTick_fake.return_val = 2000;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);
    TEST_ASSERT_EQUAL(0, esp.response_length);
    TEST_ASSERT_EQUAL(2000, esp.last_uart_activity_ms);

    TEST_ASSERT_EQUAL(1, spy_at_callback_fake.call_count);
    TEST_ASSERT_EQUAL(ESP32_ERROR, spy_at_callback_fake.arg0_val);
    TEST_ASSERT_NULL(spy_at_callback_fake.arg1_val);
    TEST_ASSERT_EQUAL(0, spy_at_callback_fake.arg2_val);
    TEST_ASSERT_EQUAL_PTR((void *)0x1234, spy_at_callback_fake.arg3_val);

    TEST_ASSERT_EQUAL_PTR(esp.response_buffer, uart_read_fake.arg1_val);
    TEST_ASSERT_EQUAL(ESP32_MAX_BUFFER_SIZE - 1, uart_read_fake.arg2_val);
}

void GIVEN_ESP32_WAITING_FOR_PROMPT_state_WHEN_esp32_tick_called_AND_prompt_not_parsed_THEN_state_stays_the_same(void)
{
    // Partial prompt sequence
    uint8_t partial[] = "OK\r\n";
    for(uint16_t i = 0; i < sizeof(partial) - 1; i++) {
        circ_buffer_write(&uart.rx_buffer, partial[i]);
    }

    esp.state = ESP32_WAITING_FOR_PROMPT;
    esp.last_uart_activity_ms = 1000;
    esp.timeout_ms = 5000;
    esp.at_callback = spy_at_callback;
    esp.response_length = 0;

    HAL_GetTick_fake.return_val = 2000;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_WAITING_FOR_PROMPT, esp.state);
    TEST_ASSERT_EQUAL(4, esp.response_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY("OK\r\n", esp.response_buffer, 4);
    TEST_ASSERT_EQUAL(2000, esp.last_uart_activity_ms);
    TEST_ASSERT_EQUAL(0, spy_at_callback_fake.call_count);

    TEST_ASSERT_EQUAL_PTR(esp.response_buffer, uart_read_fake.arg1_val);
    TEST_ASSERT_EQUAL(ESP32_MAX_BUFFER_SIZE - 1, uart_read_fake.arg2_val);
}

void GIVEN_ESP32_WAITING_FOR_PROMPT_state_WHEN_esp32_tick_called_AND_response_buffer_overflow_THEN_response_buffer_resets_AND_at_callback_fired(void)
{
    memset(esp.response_buffer, 'A', 254);
    esp.response_length = 254;

    // 1 byte pushed into ring buffer reaches 255
    circ_buffer_write(&uart.rx_buffer, 'B');

    esp.state = ESP32_WAITING_FOR_PROMPT;
    esp.last_uart_activity_ms = 1000;
    esp.timeout_ms = 5000;
    esp.at_callback = spy_at_callback;
    esp.context = (void *)0x5678;

    HAL_GetTick_fake.return_val = 2000;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);
    TEST_ASSERT_EQUAL(0, esp.response_length);
    TEST_ASSERT_EQUAL(1, uart_flush_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(&uart, uart_flush_fake.arg0_val);

    TEST_ASSERT_EQUAL(1, spy_at_callback_fake.call_count);
    TEST_ASSERT_EQUAL(ESP32_OVERFLOW, spy_at_callback_fake.arg0_val);
    TEST_ASSERT_NULL(spy_at_callback_fake.arg1_val);
    TEST_ASSERT_EQUAL(0, spy_at_callback_fake.arg2_val);
    TEST_ASSERT_EQUAL_PTR((void *)0x5678, spy_at_callback_fake.arg3_val);

    TEST_ASSERT_EQUAL_PTR(&esp.response_buffer[254], uart_read_fake.arg1_val);
    TEST_ASSERT_EQUAL(1, uart_read_fake.arg2_val);
}

void GIVEN_ESP32_WAITING_FOR_PROMPT_state_WHEN_esp32_tick_called_AND_bytes_not_read_AND_timeout_not_reached_THEN_state_stays_the_same(void)
{
    esp.state = ESP32_WAITING_FOR_PROMPT;
    esp.last_uart_activity_ms = 1000;
    esp.timeout_ms = 5000;
    esp.at_callback = spy_at_callback;
    esp.response_length = 3;
    memcpy(esp.response_buffer, "XYZ", 3);

    HAL_GetTick_fake.return_val = 4000; // 4000 - 1000 <= 5000

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_WAITING_FOR_PROMPT, esp.state);
    TEST_ASSERT_EQUAL(3, esp.response_length);
    TEST_ASSERT_EQUAL(1000, esp.last_uart_activity_ms);
    TEST_ASSERT_EQUAL(0, spy_at_callback_fake.call_count);

    TEST_ASSERT_EQUAL_PTR(&esp.response_buffer[3], uart_read_fake.arg1_val);
    TEST_ASSERT_EQUAL(252, uart_read_fake.arg2_val);
}

void GIVEN_ESP32_WAITING_FOR_PROMPT_state_WHEN_esp32_tick_called_AND_bytes_not_read_AND_timeout_reached_THEN_response_buffer_resets_AND_at_callback_fired(void)
{
    esp.state = ESP32_WAITING_FOR_PROMPT;
    esp.last_uart_activity_ms = 1000;
    esp.timeout_ms = 5000;
    esp.at_callback = spy_at_callback;
    esp.context = (void *)0xDEAD;
    esp.response_length = 5;
    memcpy(esp.response_buffer, "HELLO", 5);

    HAL_GetTick_fake.return_val = 6001; // 6001 - 1000 > 5000

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);
    TEST_ASSERT_EQUAL(0, esp.response_length);

    TEST_ASSERT_EQUAL(1, spy_at_callback_fake.call_count);
    TEST_ASSERT_EQUAL(ESP32_TIMEOUT, spy_at_callback_fake.arg0_val);
    TEST_ASSERT_NULL(spy_at_callback_fake.arg1_val);
    TEST_ASSERT_EQUAL(0, spy_at_callback_fake.arg2_val);
    TEST_ASSERT_EQUAL_PTR((void *)0xDEAD, spy_at_callback_fake.arg3_val);

    TEST_ASSERT_EQUAL_PTR(&esp.response_buffer[5], uart_read_fake.arg1_val);
    TEST_ASSERT_EQUAL(250, uart_read_fake.arg2_val);
}

void GIVEN_ESP32_WAITING_FOR_PROMPT_state_WHEN_esp32_tick_called_AND_buffer_reaches_max_AND_prompt_valid_THEN_prompt_parsed_successfully(void)
{
    uint8_t prompt_bytes[] = "OK\r\n\r\n>";
    uint16_t prompt_len = sizeof(prompt_bytes) - 1;
    uint16_t prefix_len = 248; // 255 - 7 = 248 bytes
    memset(esp.response_buffer, 'X', prefix_len);
    esp.response_length = prefix_len;

    for(uint16_t i = 0; i < prompt_len; i++) {
        circ_buffer_write(&uart.rx_buffer, prompt_bytes[i]);
    }

    esp.state = ESP32_WAITING_FOR_PROMPT;
    esp.last_uart_activity_ms = 1000;
    esp.timeout_ms = 5000;
    esp.at_callback = spy_at_callback;
    esp.context = (void *)0x1234;

    HAL_GetTick_fake.return_val = 2000;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_SENDING_BIN, esp.state);
    TEST_ASSERT_EQUAL(0, esp.response_length);
    TEST_ASSERT_EQUAL(0, uart_flush_fake.call_count);
    TEST_ASSERT_EQUAL(0, spy_at_callback_fake.call_count);

    TEST_ASSERT_EQUAL_PTR(&esp.response_buffer[248], uart_read_fake.arg1_val);
    TEST_ASSERT_EQUAL(7, uart_read_fake.arg2_val);
}

void GIVEN_ESP32_WAITING_FOR_PROMPT_state_WHEN_esp32_tick_called_AND_buffer_reaches_max_AND_error_valid_THEN_error_parsed_successfully(void)
{
    uint8_t error_bytes[] = "ERROR\r\n";
    uint16_t error_len = sizeof(error_bytes) - 1;
    uint16_t prefix_len = 248; // 255 - 7 = 248 bytes
    memset(esp.response_buffer, 'X', prefix_len);
    esp.response_length = prefix_len;

    for(uint16_t i = 0; i < error_len; i++) {
        circ_buffer_write(&uart.rx_buffer, error_bytes[i]);
    }

    esp.state = ESP32_WAITING_FOR_PROMPT;
    esp.last_uart_activity_ms = 1000;
    esp.timeout_ms = 5000;
    esp.at_callback = spy_at_callback;
    esp.context = (void *)0xABCD;

    HAL_GetTick_fake.return_val = 2000;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);
    TEST_ASSERT_EQUAL(0, esp.response_length);
    TEST_ASSERT_EQUAL(1, spy_at_callback_fake.call_count);
    TEST_ASSERT_EQUAL(ESP32_ERROR, spy_at_callback_fake.arg0_val);
    TEST_ASSERT_EQUAL_PTR((void *)0xABCD, spy_at_callback_fake.arg3_val);

    TEST_ASSERT_EQUAL_PTR(&esp.response_buffer[248], uart_read_fake.arg1_val);
    TEST_ASSERT_EQUAL(7, uart_read_fake.arg2_val);
}

void GIVEN_ESP32_WAITING_FOR_PROMPT_state_WHEN_esp32_tick_called_AND_buffer_already_full_AND_no_read_THEN_overflow_fires_without_timeout(void)
{
    memset(esp.response_buffer, 'Z', 255);
    esp.response_length = 255;

    esp.state = ESP32_WAITING_FOR_PROMPT;
    esp.last_uart_activity_ms = 1000;
    esp.timeout_ms = 5000;
    esp.at_callback = spy_at_callback;
    esp.context = (void *)0x9999;

    // Time difference is well within timeout (2000 - 1000 <= 5000), read_in_tick will be 0
    HAL_GetTick_fake.return_val = 2000;

    esp32_tick(&esp);

    // Verifies it doesn't get blocked behind read_in_tick == 0 or wait for timeout
    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);
    TEST_ASSERT_EQUAL(0, esp.response_length);
    TEST_ASSERT_EQUAL(1, uart_flush_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(&uart, uart_flush_fake.arg0_val);

    TEST_ASSERT_EQUAL(1, spy_at_callback_fake.call_count);
    TEST_ASSERT_EQUAL(ESP32_OVERFLOW, spy_at_callback_fake.arg0_val);
    TEST_ASSERT_NULL(spy_at_callback_fake.arg1_val);
    TEST_ASSERT_EQUAL(0, spy_at_callback_fake.arg2_val);
    TEST_ASSERT_EQUAL_PTR((void *)0x9999, spy_at_callback_fake.arg3_val);

    TEST_ASSERT_EQUAL(0, uart_read_fake.call_count);
}

void GIVEN_ESP32_SENDING_BIN_state_WHEN_esp32_tick_called_AND_whole_payload_written_THEN_transitions_to_ESP32_RECEIVING_BIN_SEND_STATUS_AND_last_activity_updated(void)
{
    uint8_t payload[] = "deadbeef";
    uint16_t payload_len = sizeof(payload) - 1;

    memcpy(esp.send_buffer, payload, payload_len);
    esp.send_length = payload_len;
    esp.total_send = 0;
    esp.state = ESP32_SENDING_BIN;
    esp.last_uart_activity_ms = 1000;
    esp.timeout_ms = 5000;
    esp.at_callback = spy_at_callback;

    HAL_GetTick_fake.return_val = 2500;
    uart_write_fake.return_val = payload_len;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_RECEIVING_BIN_SEND_STATUS, esp.state);
    TEST_ASSERT_EQUAL(payload_len, esp.total_send);
    TEST_ASSERT_EQUAL(2500, esp.last_uart_activity_ms);
    TEST_ASSERT_EQUAL(1, uart_write_fake.call_count);

    const uint8_t *written_ptr = uart_write_fake.arg1_val;
    uint16_t written_len = uart_write_fake.arg2_val;
    TEST_ASSERT_EQUAL_PTR(esp.send_buffer, written_ptr);
    TEST_ASSERT_EQUAL(payload_len, written_len);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(payload, written_ptr, payload_len);

    TEST_ASSERT_EQUAL(0, spy_at_callback_fake.call_count);
}

void GIVEN_ESP32_SENDING_BIN_state_WHEN_esp32_tick_called_AND_part_of_payload_written_THEN_state_stays_the_same_AND_progress_tracked(void)
{
    uint8_t payload[] = "deadbeef";
    uint16_t payload_len = sizeof(payload) - 1;

    memcpy(esp.send_buffer, payload, payload_len);
    esp.send_length = payload_len;
    esp.total_send = 0;
    esp.state = ESP32_SENDING_BIN;
    esp.last_uart_activity_ms = 1000;
    esp.timeout_ms = 5000;
    esp.at_callback = spy_at_callback;

    HAL_GetTick_fake.return_val = 2500;
    uart_write_fake.return_val = 4; // partial write

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_SENDING_BIN, esp.state);
    TEST_ASSERT_EQUAL(4, esp.total_send);
    TEST_ASSERT_EQUAL(2500, esp.last_uart_activity_ms);
    TEST_ASSERT_EQUAL(1, uart_write_fake.call_count);

    TEST_ASSERT_EQUAL_PTR(esp.send_buffer, uart_write_fake.arg1_val);
    TEST_ASSERT_EQUAL(payload_len, uart_write_fake.arg2_val);

    TEST_ASSERT_EQUAL(0, spy_at_callback_fake.call_count);
}

void GIVEN_ESP32_SENDING_BIN_state_WHEN_esp32_tick_called_AND_no_bytes_written_AND_timeout_reached_THEN_at_callback_triggered_with_timeout(void)
{
    uint8_t payload[] = "deadbeef";
    uint16_t payload_len = sizeof(payload) - 1;

    memcpy(esp.send_buffer, payload, payload_len);
    esp.send_length = payload_len;
    esp.total_send = 0;
    esp.state = ESP32_SENDING_BIN;
    esp.last_uart_activity_ms = 1000;
    esp.timeout_ms = 5000;
    esp.at_callback = spy_at_callback;
    esp.context = (void *)0xABCD;

    HAL_GetTick_fake.return_val = 6001; // 6001 - 1000 > 5000 (timeout reached)
    uart_write_fake.return_val = 0;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);
    TEST_ASSERT_EQUAL(0, esp.response_length);
    TEST_ASSERT_EQUAL(1, spy_at_callback_fake.call_count);
    TEST_ASSERT_EQUAL(ESP32_TIMEOUT, spy_at_callback_fake.arg0_val);
    TEST_ASSERT_NULL(spy_at_callback_fake.arg1_val);
    TEST_ASSERT_EQUAL(0, spy_at_callback_fake.arg2_val);
    TEST_ASSERT_EQUAL_PTR((void *)0xABCD, spy_at_callback_fake.arg3_val);
}

void GIVEN_ESP32_SENDING_BIN_state_WHEN_esp32_tick_called_AND_no_bytes_written_AND_timeout_not_reached_THEN_at_callback_not_triggered(void)
{
    uint8_t payload[] = "deadbeef";
    uint16_t payload_len = sizeof(payload) - 1;

    memcpy(esp.send_buffer, payload, payload_len);
    esp.send_length = payload_len;
    esp.total_send = 0;
    esp.state = ESP32_SENDING_BIN;
    esp.last_uart_activity_ms = 1000;
    esp.timeout_ms = 5000;
    esp.at_callback = spy_at_callback;

    HAL_GetTick_fake.return_val = 4000; // 4000 - 1000 <= 5000
    uart_write_fake.return_val = 0;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_SENDING_BIN, esp.state);
    TEST_ASSERT_EQUAL(0, esp.total_send);
    TEST_ASSERT_EQUAL(1000, esp.last_uart_activity_ms);
    TEST_ASSERT_EQUAL(0, spy_at_callback_fake.call_count);
}

void GIVEN_ESP32_SENDING_BIN_state_WHEN_esp32_tick_called_across_multiple_steps_THEN_offsets_and_lengths_tracked_AND_transitions_to_ESP32_RECEIVING_BIN_SEND_STATUS(void)
{
    uint8_t payload[] = "\x01\x02\x03\x04\x05\x06\x07\x08\x09\x0A";
    uint16_t payload_len = 10;

    memcpy(esp.send_buffer, payload, payload_len);
    esp.send_length = payload_len;
    esp.total_send = 0;
    esp.state = ESP32_SENDING_BIN;
    esp.last_uart_activity_ms = 1000;
    esp.timeout_ms = 5000;
    esp.at_callback = spy_at_callback;

    // --- Tick 1: partial write of 3 bytes ---
    HAL_GetTick_fake.return_val = 1100;
    uart_write_fake.return_val = 3;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_SENDING_BIN, esp.state);
    TEST_ASSERT_EQUAL(3, esp.total_send);
    TEST_ASSERT_EQUAL(1100, esp.last_uart_activity_ms);
    TEST_ASSERT_EQUAL(1, uart_write_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(esp.send_buffer, uart_write_fake.arg1_history[0]);
    TEST_ASSERT_EQUAL(10, uart_write_fake.arg2_history[0]);

    // --- Tick 2: write remaining 7 bytes ---
    HAL_GetTick_fake.return_val = 1300;
    uart_write_fake.return_val = 7;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_RECEIVING_BIN_SEND_STATUS, esp.state);
    TEST_ASSERT_EQUAL(10, esp.total_send);
    TEST_ASSERT_EQUAL(1300, esp.last_uart_activity_ms);
    TEST_ASSERT_EQUAL(2, uart_write_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(esp.send_buffer + 3, uart_write_fake.arg1_history[1]);
    TEST_ASSERT_EQUAL(7, uart_write_fake.arg2_history[1]);
    TEST_ASSERT_EQUAL(0, spy_at_callback_fake.call_count);
}

void GIVEN_ESP32_RECEIVING_BIN_SEND_STATUS_state_WHEN_esp32_tick_called_AND_send_ok_received_THEN_transitions_to_ESP32_IDLE_AND_at_callback_fired_with_ok(void)
{
    uint8_t send_ok_data[] = "SEND OK\r\n";
    for(uint16_t i = 0; i < sizeof(send_ok_data) - 1; i++) {
        circ_buffer_write(&uart.rx_buffer, send_ok_data[i]);
    }

    esp.state = ESP32_RECEIVING_BIN_SEND_STATUS;
    esp.last_uart_activity_ms = 1000;
    esp.timeout_ms = 5000;
    esp.at_callback = spy_at_callback;
    esp.context = (void *)0x1234;
    esp.response_length = 0;

    HAL_GetTick_fake.return_val = 2000;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);
    TEST_ASSERT_EQUAL(0, esp.response_length);
    TEST_ASSERT_EQUAL(2000, esp.last_uart_activity_ms);

    TEST_ASSERT_EQUAL(1, spy_at_callback_fake.call_count);
    TEST_ASSERT_EQUAL(ESP32_OK, spy_at_callback_fake.arg0_val);
    TEST_ASSERT_NULL(spy_at_callback_fake.arg1_val);
    TEST_ASSERT_EQUAL(0, spy_at_callback_fake.arg2_val);
    TEST_ASSERT_EQUAL_PTR((void *)0x1234, spy_at_callback_fake.arg3_val);

    TEST_ASSERT_EQUAL_PTR(esp.response_buffer, uart_read_fake.arg1_val);
    TEST_ASSERT_EQUAL(ESP32_MAX_BUFFER_SIZE - 1, uart_read_fake.arg2_val);
}

void GIVEN_ESP32_RECEIVING_BIN_SEND_STATUS_state_WHEN_esp32_tick_called_AND_error_received_THEN_transitions_to_ESP32_IDLE_AND_at_callback_fired_with_error(void)
{
    uint8_t err_data[] = "ERROR\r\n";
    for(uint16_t i = 0; i < sizeof(err_data) - 1; i++) {
        circ_buffer_write(&uart.rx_buffer, err_data[i]);
    }

    esp.state = ESP32_RECEIVING_BIN_SEND_STATUS;
    esp.last_uart_activity_ms = 1000;
    esp.timeout_ms = 5000;
    esp.at_callback = spy_at_callback;
    esp.context = (void *)0xABCD;
    esp.response_length = 0;

    HAL_GetTick_fake.return_val = 2000;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);
    TEST_ASSERT_EQUAL(0, esp.response_length);
    TEST_ASSERT_EQUAL(2000, esp.last_uart_activity_ms);

    TEST_ASSERT_EQUAL(1, spy_at_callback_fake.call_count);
    TEST_ASSERT_EQUAL(ESP32_ERROR, spy_at_callback_fake.arg0_val);
    TEST_ASSERT_NULL(spy_at_callback_fake.arg1_val);
    TEST_ASSERT_EQUAL(0, spy_at_callback_fake.arg2_val);
    TEST_ASSERT_EQUAL_PTR((void *)0xABCD, spy_at_callback_fake.arg3_val);
}

void GIVEN_ESP32_RECEIVING_BIN_SEND_STATUS_state_WHEN_esp32_tick_called_AND_status_not_parsed_THEN_state_stays_the_same(void)
{
    uint8_t partial[] = "SEND ";
    for(uint16_t i = 0; i < sizeof(partial) - 1; i++) {
        circ_buffer_write(&uart.rx_buffer, partial[i]);
    }

    esp.state = ESP32_RECEIVING_BIN_SEND_STATUS;
    esp.last_uart_activity_ms = 1000;
    esp.timeout_ms = 5000;
    esp.at_callback = spy_at_callback;
    esp.response_length = 0;

    HAL_GetTick_fake.return_val = 2000;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_RECEIVING_BIN_SEND_STATUS, esp.state);
    TEST_ASSERT_EQUAL(5, esp.response_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY("SEND ", esp.response_buffer, 5);
    TEST_ASSERT_EQUAL(2000, esp.last_uart_activity_ms);
    TEST_ASSERT_EQUAL(0, spy_at_callback_fake.call_count);
}

void GIVEN_ESP32_RECEIVING_BIN_SEND_STATUS_state_WHEN_esp32_tick_called_AND_response_buffer_overflow_THEN_response_buffer_resets_AND_at_callback_fired(void)
{
    memset(esp.response_buffer, 'A', 254);
    esp.response_length = 254;

    circ_buffer_write(&uart.rx_buffer, 'B');

    esp.state = ESP32_RECEIVING_BIN_SEND_STATUS;
    esp.last_uart_activity_ms = 1000;
    esp.timeout_ms = 5000;
    esp.at_callback = spy_at_callback;
    esp.context = (void *)0x5678;

    HAL_GetTick_fake.return_val = 2000;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);
    TEST_ASSERT_EQUAL(0, esp.response_length);
    TEST_ASSERT_EQUAL(1, uart_flush_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(&uart, uart_flush_fake.arg0_val);

    TEST_ASSERT_EQUAL(1, spy_at_callback_fake.call_count);
    TEST_ASSERT_EQUAL(ESP32_OVERFLOW, spy_at_callback_fake.arg0_val);
    TEST_ASSERT_NULL(spy_at_callback_fake.arg1_val);
    TEST_ASSERT_EQUAL(0, spy_at_callback_fake.arg2_val);
    TEST_ASSERT_EQUAL_PTR((void *)0x5678, spy_at_callback_fake.arg3_val);
}

void GIVEN_ESP32_RECEIVING_BIN_SEND_STATUS_state_WHEN_esp32_tick_called_AND_buffer_reaches_max_AND_send_ok_valid_THEN_status_parsed_successfully(void)
{
    uint8_t send_ok_bytes[] = "SEND OK\r\n";
    uint16_t send_ok_len = sizeof(send_ok_bytes) - 1;
    uint16_t prefix_len = 246; // 255 - 9 = 246 bytes
    memset(esp.response_buffer, 'X', prefix_len);
    esp.response_length = prefix_len;

    for(uint16_t i = 0; i < send_ok_len; i++) {
        circ_buffer_write(&uart.rx_buffer, send_ok_bytes[i]);
    }

    esp.state = ESP32_RECEIVING_BIN_SEND_STATUS;
    esp.last_uart_activity_ms = 1000;
    esp.timeout_ms = 5000;
    esp.at_callback = spy_at_callback;
    esp.context = (void *)0x1234;

    HAL_GetTick_fake.return_val = 2000;

    esp32_tick(&esp);

    // Parsing takes precedence over overflow
    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);
    TEST_ASSERT_EQUAL(0, esp.response_length);
    TEST_ASSERT_EQUAL(0, uart_flush_fake.call_count);
    TEST_ASSERT_EQUAL(1, spy_at_callback_fake.call_count);
    TEST_ASSERT_EQUAL(ESP32_OK, spy_at_callback_fake.arg0_val);
}

void GIVEN_ESP32_RECEIVING_BIN_SEND_STATUS_state_WHEN_esp32_tick_called_AND_buffer_reaches_max_AND_error_valid_THEN_error_parsed_successfully(void)
{
    uint8_t error_bytes[] = "ERROR\r\n";
    uint16_t error_len = sizeof(error_bytes) - 1;
    uint16_t prefix_len = 248; // 255 - 7 = 248 bytes
    memset(esp.response_buffer, 'X', prefix_len);
    esp.response_length = prefix_len;

    for(uint16_t i = 0; i < error_len; i++) {
        circ_buffer_write(&uart.rx_buffer, error_bytes[i]);
    }

    esp.state = ESP32_RECEIVING_BIN_SEND_STATUS;
    esp.last_uart_activity_ms = 1000;
    esp.timeout_ms = 5000;
    esp.at_callback = spy_at_callback;
    esp.context = (void *)0xABCD;

    HAL_GetTick_fake.return_val = 2000;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);
    TEST_ASSERT_EQUAL(0, esp.response_length);
    TEST_ASSERT_EQUAL(0, uart_flush_fake.call_count);
    TEST_ASSERT_EQUAL(1, spy_at_callback_fake.call_count);
    TEST_ASSERT_EQUAL(ESP32_ERROR, spy_at_callback_fake.arg0_val);
    TEST_ASSERT_NULL(spy_at_callback_fake.arg1_val);
    TEST_ASSERT_EQUAL(0, spy_at_callback_fake.arg2_val);
    TEST_ASSERT_EQUAL_PTR((void *)0xABCD, spy_at_callback_fake.arg3_val);
}

void GIVEN_ESP32_RECEIVING_BIN_SEND_STATUS_state_WHEN_esp32_tick_called_AND_buffer_already_full_AND_no_read_THEN_overflow_fires_without_timeout(void)
{
    memset(esp.response_buffer, 'Z', 255);
    esp.response_length = 255;

    esp.state = ESP32_RECEIVING_BIN_SEND_STATUS;
    esp.last_uart_activity_ms = 1000;
    esp.timeout_ms = 5000;
    esp.at_callback = spy_at_callback;
    esp.context = (void *)0x9999;

    HAL_GetTick_fake.return_val = 2000; // Well within timeout window

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);
    TEST_ASSERT_EQUAL(0, esp.response_length);
    TEST_ASSERT_EQUAL(1, uart_flush_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(&uart, uart_flush_fake.arg0_val);

    TEST_ASSERT_EQUAL(1, spy_at_callback_fake.call_count);
    TEST_ASSERT_EQUAL(ESP32_OVERFLOW, spy_at_callback_fake.arg0_val);
    TEST_ASSERT_NULL(spy_at_callback_fake.arg1_val);
    TEST_ASSERT_EQUAL(0, spy_at_callback_fake.arg2_val);
    TEST_ASSERT_EQUAL_PTR((void *)0x9999, spy_at_callback_fake.arg3_val);
}

void GIVEN_ESP32_RECEIVING_BIN_SEND_STATUS_state_WHEN_esp32_tick_called_AND_bytes_not_read_AND_timeout_not_reached_THEN_state_stays_the_same(void)
{
    esp.state = ESP32_RECEIVING_BIN_SEND_STATUS;
    esp.last_uart_activity_ms = 1000;
    esp.timeout_ms = 5000;
    esp.at_callback = spy_at_callback;
    esp.response_length = 3;
    memcpy(esp.response_buffer, "XYZ", 3);

    HAL_GetTick_fake.return_val = 4000; // 4000 - 1000 <= 5000

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_RECEIVING_BIN_SEND_STATUS, esp.state);
    TEST_ASSERT_EQUAL(3, esp.response_length);
    TEST_ASSERT_EQUAL(1000, esp.last_uart_activity_ms);
    TEST_ASSERT_EQUAL(0, spy_at_callback_fake.call_count);
}

void GIVEN_ESP32_RECEIVING_BIN_SEND_STATUS_state_WHEN_esp32_tick_called_AND_bytes_not_read_AND_timeout_reached_THEN_response_buffer_resets_AND_at_callback_fired(void)
{
    esp.state = ESP32_RECEIVING_BIN_SEND_STATUS;
    esp.last_uart_activity_ms = 1000;
    esp.timeout_ms = 5000;
    esp.at_callback = spy_at_callback;
    esp.context = (void *)0xDEAD;
    esp.response_length = 5;
    memcpy(esp.response_buffer, "HELLO", 5);

    HAL_GetTick_fake.return_val = 6001; // 6001 - 1000 > 5000

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);
    TEST_ASSERT_EQUAL(0, esp.response_length);

    TEST_ASSERT_EQUAL(1, spy_at_callback_fake.call_count);
    TEST_ASSERT_EQUAL(ESP32_TIMEOUT, spy_at_callback_fake.arg0_val);
    TEST_ASSERT_NULL(spy_at_callback_fake.arg1_val);
    TEST_ASSERT_EQUAL(0, spy_at_callback_fake.arg2_val);
    TEST_ASSERT_EQUAL_PTR((void *)0xDEAD, spy_at_callback_fake.arg3_val);
}

int main() {
    UNITY_BEGIN();

    printf("[esp32_init()]---------------------------------------\n");
    RUN_TEST(GIVEN_NULL_pointers_WHEN_esp32_init_called_THEN_false_returned);
    RUN_TEST(WHEN_esp32_init_called_THEN_fields_are_set);
    printf("\n");

    printf("[esp32_send_at_command_async()]------------------------\n");
    printf("Scheduling at send\n");
    RUN_TEST(GIVEN_ESP32_IDLE_state_WHEN_esp32_send_at_command_async_called_THEN_ESP32_TASK_STARTED_returned_AND_transitioned_to_ESP32_SENDING_state);
    RUN_TEST(GIVEN_invalid_input_WHEN_esp32_send_at_command_async_called_THEN_ESP32_TASK_REJECTED_returned);
    RUN_TEST(GIVEN_esp_busy_WHEN_esp32_send_at_command_async_called_THEN_ESP32_TASK_BUSY_returned_AND_send_not_started);
    printf("\n");

    printf("[esp32_send_binary_async()]---------------------------------\n");
    printf("Scheduling bind send\n");
    RUN_TEST(WHEN_esp32_send_binary_async_called_THEN_payload_is_set_AND_transitions_to_ESP32_INIT_BIN_SEND);
    RUN_TEST(GIVEN_invalid_inputs_WHEN_esp32_send_binary_async_called_THEN_ESP32_TASK_REJECTED_returned);
    RUN_TEST(GIVEN_esp_busy_WHEN_esp32_send_binary_async_called_THEN_ESP32_TASK_BUSY_returned);
    printf("\n");

    printf("[esp32_tick()]---------------------------------------------\n");
    printf("Consuming IPDs and network events on tick\n");
    RUN_TEST(GIVEN_NULL_pointer_WHEN_esp32_tick_called_THEN_returns_safely_without_crash);
    RUN_TEST(GIVEN_uart_has_bytes_WHEN_esp32_tick_called_THEN_reads_uart_AND_updates_activity_timestamp);
    RUN_TEST(GIVEN_uart_has_bytes_WHEN_esp32_tick_called_THEN_reads_uart_bytes_until_buffer_full);
    RUN_TEST(GIVEN_uart_has_ipd_msg_bytes_WHEN_esp32_tick_called_THEN_ipd_consumed_AND_callback_invoked);
    RUN_TEST(GIVEN_uart_has_network_msg_bytes_WHEN_esp32_tick_called_THEN_network_event_consumed_AND_callback_fired);
    RUN_TEST(GIVEN_uart_has_multiple_events_WHEN_esp32_tick_called_THEN_all_events_consumed_AND_callback_fired);
    RUN_TEST(GIVEN_ipd_callback_is_NULL_WHEN_esp32_tick_called_AND_ipd_received_THEN_ipd_consumed_safely_without_crash);
    RUN_TEST(GIVEN_uart_has_ipd_surrounded_by_other_bytes_WHEN_esp32_tick_called_THEN_only_ipd_removed_AND_surrounding_bytes_preserved);
    RUN_TEST(GIVEN_uart_has_consecutive_ipd_messages_WHEN_esp32_tick_called_THEN_all_ipds_consumed_in_order);
    RUN_TEST(GIVEN_uart_has_wifi_disconnect_msg_WHEN_esp32_tick_called_THEN_event_consumed_AND_network_callback_fired);
    RUN_TEST(GIVEN_uart_has_wifi_got_ip_msg_WHEN_esp32_tick_called_THEN_event_consumed_AND_network_callback_fired);
    RUN_TEST(GIVEN_uart_has_tcp_connected_msg_WHEN_esp32_tick_called_THEN_event_consumed_AND_network_callback_fired);
    RUN_TEST(GIVEN_uart_has_wifi_connected_msg_WHEN_esp32_tick_called_THEN_event_consumed_AND_callback_not_fired);
    RUN_TEST(GIVEN_network_callback_is_NULL_WHEN_esp32_tick_called_AND_network_event_received_THEN_event_consumed_safely_without_crash);

    printf("Handling ESP32_IDLE state\n");
    RUN_TEST(GIVEN_ESP32_IDLE_state_WHEN_esp32_tick_called_THEN_nothing_happens);

    printf("Handling ESP32_SENDING state\n");
    RUN_TEST(GIVEN_ESP32_SENDING_state_WHEN_esp32_tick_called_AND_whole_msg_written_THEN_transitions_to_ESP32_RECEIVING_AND_last_activity_updated);
    RUN_TEST(GIVEN_ESP32_SENDING_state_WHEN_esp32_tick_called_AND_no_bytes_written_AND_timeout_reached_THEN_at_callback_triggered_with_timeout);
    RUN_TEST(GIVEN_ESP32_SENDING_state_WHEN_esp32_tick_called_AND_no_bytes_written_AND_timeout_not_reached_THEN_at_callback_not_triggered);
    RUN_TEST(GIVEN_ESP32_SENDING_state_WHEN_esp32_tick_called_across_multiple_steps_THEN_offsets_and_lengths_tracked_AND_transitions_to_ESP32_RECEIVING);

    printf("Handling ESP32_RECEIVING state\n");
    RUN_TEST(GIVEN_ESP32_RECEIVING_state_WHEN_esp32_tick_called_AND_at_response_parsed_THEN_transitions_to_ESP32_IDLE_AND_response_consumed);
    RUN_TEST(GIVEN_ESP32_RECEIVING_state_WHEN_esp32_tick_called_AND_at_response_not_parsed_THEN_state_stays_the_same);
    RUN_TEST(GIVEN_ESP32_RECEIVING_state_WHEN_esp32_tick_called_AND_response_buffer_overflow_THEN_response_buffer_resets_AND_at_callback_fired);
    RUN_TEST(GIVEN_ESP32_RECEIVING_state_WHEN_esp32_tick_called_AND_bytes_not_read_AND_timeout_not_reached_THEN_state_stays_the_same);
    RUN_TEST(GIVEN_ESP32_RECEIVING_state_WHEN_esp32_tick_called_AND_bytes_not_read_AND_timeout_reached_THEN_response_buffer_resest_AND_at_callback_fired);
    RUN_TEST(GIVEN_ESP32_RECEIVING_state_WHEN_buffer_reaches_max_AND_response_valid_THEN_response_parsed_successfully);
    RUN_TEST(GIVEN_ESP32_RECEIVING_state_WHEN_buffer_reaches_max_AND_response_unparseable_THEN_overflow_fired);

    printf("Handling ESP32_INIT_BIN_SEND state\n");
    RUN_TEST(GIVEN_ESP32_INIT_BIN_SEND_state_WHEN_esp32_tick_called_AND_whole_cip_cmd_written_THEN_transitions_to_ESP32_WAITING_FOR_PROMPT_AND_last_activity_updated);
    RUN_TEST(GIVEN_ESP32_INIT_BIN_SEND_state_WHEN_esp32_tick_called_AND_part_of_cip_cmd_written_THEN_state_stays_the_same_AND_progress_tracked);
    RUN_TEST(GIVEN_ESP32_INIT_BIN_SEND_state_WHEN_esp32_tick_called_AND_no_bytes_written_AND_timeout_reached_THEN_at_callback_triggered_with_timeout);
    RUN_TEST(GIVEN_ESP32_INIT_BIN_SEND_state_WHEN_esp32_tick_called_AND_no_bytes_written_AND_timeout_not_reached_THEN_at_callback_not_triggered);
    RUN_TEST(GIVEN_ESP32_INIT_BIN_SEND_state_WHEN_esp32_tick_called_across_multiple_steps_THEN_offsets_and_lengths_tracked_AND_transitions_to_ESP32_WAITING_FOR_PROMPT);

    printf("Handling ESP32_WAITING_FOR_PROMPT state\n");
    RUN_TEST(GIVEN_ESP32_WAITING_FOR_PROMPT_state_WHEN_esp32_tick_called_AND_prompt_received_THEN_transitions_to_ESP32_SENDING_BIN_AND_response_consumed);
    RUN_TEST(GIVEN_ESP32_WAITING_FOR_PROMPT_state_WHEN_esp32_tick_called_AND_error_received_THEN_transitions_to_ESP32_IDLE_AND_at_callback_fired_with_error);
    RUN_TEST(GIVEN_ESP32_WAITING_FOR_PROMPT_state_WHEN_esp32_tick_called_AND_prompt_not_parsed_THEN_state_stays_the_same);
    RUN_TEST(GIVEN_ESP32_WAITING_FOR_PROMPT_state_WHEN_esp32_tick_called_AND_bytes_not_read_AND_timeout_not_reached_THEN_state_stays_the_same);
    RUN_TEST(GIVEN_ESP32_WAITING_FOR_PROMPT_state_WHEN_esp32_tick_called_AND_bytes_not_read_AND_timeout_reached_THEN_response_buffer_resets_AND_at_callback_fired);
    RUN_TEST(GIVEN_ESP32_WAITING_FOR_PROMPT_state_WHEN_esp32_tick_called_AND_response_buffer_overflow_THEN_response_buffer_resets_AND_at_callback_fired);
    RUN_TEST(GIVEN_ESP32_WAITING_FOR_PROMPT_state_WHEN_esp32_tick_called_AND_buffer_reaches_max_AND_prompt_valid_THEN_prompt_parsed_successfully);
    RUN_TEST(GIVEN_ESP32_WAITING_FOR_PROMPT_state_WHEN_esp32_tick_called_AND_buffer_reaches_max_AND_error_valid_THEN_error_parsed_successfully);
    RUN_TEST(GIVEN_ESP32_WAITING_FOR_PROMPT_state_WHEN_esp32_tick_called_AND_buffer_already_full_AND_no_read_THEN_overflow_fires_without_timeout);

    printf("Handling ESP32_SENDING_BIN state\n");
    RUN_TEST(GIVEN_ESP32_SENDING_BIN_state_WHEN_esp32_tick_called_AND_whole_payload_written_THEN_transitions_to_ESP32_RECEIVING_BIN_SEND_STATUS_AND_last_activity_updated);
    RUN_TEST(GIVEN_ESP32_SENDING_BIN_state_WHEN_esp32_tick_called_AND_part_of_payload_written_THEN_state_stays_the_same_AND_progress_tracked);
    RUN_TEST(GIVEN_ESP32_SENDING_BIN_state_WHEN_esp32_tick_called_AND_no_bytes_written_AND_timeout_reached_THEN_at_callback_triggered_with_timeout);
    RUN_TEST(GIVEN_ESP32_SENDING_BIN_state_WHEN_esp32_tick_called_AND_no_bytes_written_AND_timeout_not_reached_THEN_at_callback_not_triggered);
    RUN_TEST(GIVEN_ESP32_SENDING_BIN_state_WHEN_esp32_tick_called_across_multiple_steps_THEN_offsets_and_lengths_tracked_AND_transitions_to_ESP32_RECEIVING_BIN_SEND_STATUS);

    printf("Handling ESP32_RECEIVING_BIN_SEND_STATUS state\n");
    RUN_TEST(GIVEN_ESP32_RECEIVING_BIN_SEND_STATUS_state_WHEN_esp32_tick_called_AND_send_ok_received_THEN_transitions_to_ESP32_IDLE_AND_at_callback_fired_with_ok);
    RUN_TEST(GIVEN_ESP32_RECEIVING_BIN_SEND_STATUS_state_WHEN_esp32_tick_called_AND_error_received_THEN_transitions_to_ESP32_IDLE_AND_at_callback_fired_with_error);
    RUN_TEST(GIVEN_ESP32_RECEIVING_BIN_SEND_STATUS_state_WHEN_esp32_tick_called_AND_status_not_parsed_THEN_state_stays_the_same);
    RUN_TEST(GIVEN_ESP32_RECEIVING_BIN_SEND_STATUS_state_WHEN_esp32_tick_called_AND_response_buffer_overflow_THEN_response_buffer_resets_AND_at_callback_fired);
    RUN_TEST(GIVEN_ESP32_RECEIVING_BIN_SEND_STATUS_state_WHEN_esp32_tick_called_AND_buffer_reaches_max_AND_send_ok_valid_THEN_status_parsed_successfully);
    RUN_TEST(GIVEN_ESP32_RECEIVING_BIN_SEND_STATUS_state_WHEN_esp32_tick_called_AND_buffer_reaches_max_AND_error_valid_THEN_error_parsed_successfully);
    RUN_TEST(GIVEN_ESP32_RECEIVING_BIN_SEND_STATUS_state_WHEN_esp32_tick_called_AND_buffer_already_full_AND_no_read_THEN_overflow_fires_without_timeout);
    RUN_TEST(GIVEN_ESP32_RECEIVING_BIN_SEND_STATUS_state_WHEN_esp32_tick_called_AND_bytes_not_read_AND_timeout_not_reached_THEN_state_stays_the_same);
    RUN_TEST(GIVEN_ESP32_RECEIVING_BIN_SEND_STATUS_state_WHEN_esp32_tick_called_AND_bytes_not_read_AND_timeout_reached_THEN_response_buffer_resets_AND_at_callback_fired);
    printf("\n");

    return UNITY_END();
}
