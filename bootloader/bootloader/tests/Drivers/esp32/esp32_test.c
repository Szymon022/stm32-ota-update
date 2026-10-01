#include "circular_buffer.h"
#include "esp32.h"
#include "unity.h"
#include "fff.h"
#include "unity_internals.h"
#include <stddef.h>
#include <stdint.h>
#include <string.h>

DEFINE_FFF_GLOBALS;

static Esp32 esp;
static uint8_t tx_backing_buffer[1024];
static uint8_t rx_backing_buffer[1024];
static Uart uart;

FAKE_VALUE_FUNC(uint32_t, HAL_GetTick);
FAKE_VALUE_FUNC(uint16_t, uart_write, Uart *, uint8_t *, uint16_t);
FAKE_VALUE_FUNC(uint16_t, uart_read, Uart *, uint8_t *, uint16_t);

void setUp(void) {
    memset(tx_backing_buffer, 0, sizeof(tx_backing_buffer));
    memset(rx_backing_buffer, 0, sizeof(rx_backing_buffer));
    circ_buffer_init(&uart.rx_buffer, rx_backing_buffer, sizeof(rx_backing_buffer));
    circ_buffer_init(&uart.tx_buffer, tx_backing_buffer, sizeof(tx_backing_buffer));

    memset(&esp, 0, sizeof(Esp32));
    esp32_init(&esp, &uart);
    RESET_FAKE(HAL_GetTick);
    RESET_FAKE(uart_write);
    RESET_FAKE(uart_read);
}

void tearDown(void) {
}


void GIVEN_NULL_pointers_WHEN_esp32_init_called_THEN_false_returned(void)
{
    bool result = esp32_init(NULL, &uart);
    TEST_ASSERT_FALSE(result);

    result = esp32_init(&esp, NULL);
    TEST_ASSERT_FALSE(result);
}

void WHEN_esp32_init_called_THEN_fields_are_set(void)
{
    TEST_ASSERT_TRUE(esp32_init(&esp, &uart));

    TEST_ASSERT_EQUAL_PTR(&uart, esp.uart);
    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);

    TEST_ASSERT_EQUAL(0, esp.send_length);
    TEST_ASSERT_EQUAL(0, esp.total_send);
    TEST_ASSERT_EQUAL(ESP32_SEND_PENDING, esp.send_status);

    TEST_ASSERT_EQUAL(0, esp.response_length);
    TEST_ASSERT_EQUAL(ESP32_RESPONSE_PENDING, esp.response_status);
}

void GIVEN_invalid_input_WHEN_esp32_send_at_command_async_called_THEN_ESP32_TASK_REJECTED_returned()
{
    Esp32TaskStatus result = esp32_send_at_command_async(NULL, (uint8_t *)"AT\r\n", 4, 500);

    TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, result);

    // null bytes
    result = esp32_send_at_command_async(&esp, NULL, 15, 500);
    TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, result);

    // 0 length
    result = esp32_send_at_command_async(&esp, (uint8_t *)"AT\r\n", 0, 500);
    TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, result);

    // 0 timeout
    result = esp32_send_at_command_async(&esp, (uint8_t *)"AT\r\n", 4, 0);
    TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, result);

    // length > max_length
    result = esp32_send_at_command_async(&esp, (uint8_t *)"AT\r\n", 10004, 500);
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
    esp.send_timeout_ms = 1000;
    esp.send_status = ESP32_SEND_TIMEOUT;
    esp.last_activity_ms = 3000;

    Esp32TaskStatus status = esp32_send_at_command_async(&esp, cmd, cmd_len, 500);

    TEST_ASSERT_EQUAL(ESP32_TASK_STARTED, status);
    TEST_ASSERT_EQUAL(ESP32_SENDING, esp.state);

    TEST_ASSERT_EQUAL_UINT8_ARRAY(esp.send_buffer, cmd, cmd_len);
    TEST_ASSERT_EQUAL(cmd_len, esp.send_length);
    TEST_ASSERT_EQUAL(0, esp.total_send);
    TEST_ASSERT_EQUAL(500, esp.send_timeout_ms);
    TEST_ASSERT_EQUAL(ESP32_SEND_PENDING, esp.send_status);
    TEST_ASSERT_EQUAL(6969, esp.last_activity_ms);
}

void GIVEN_esp_busy_WHEN_esp32_send_at_command_async_called_THEN_ESP32_TASK_BUSY_returned_AND_send_not_started(void)
{
    esp.state = ESP32_SENDING_BIN;
    uint8_t cmd[] = "AT\r\n";
    uint16_t cmd_len = sizeof(cmd) - 1;

    Esp32TaskStatus status = esp32_send_at_command_async(&esp, cmd, cmd_len, 500);

    TEST_ASSERT_EQUAL(ESP32_TASK_BUSY, status);
    TEST_ASSERT_EQUAL(ESP32_SENDING_BIN, esp.state);
}

void GIVEN_invalid_inputs_WHEN_esp32_send_binary_async_called_THEN_ESP32_TASK_REJECTED_returned()
{
    Esp32TaskStatus status;
    uint8_t payload[] = "cafebabe";
    uint16_t payload_len = sizeof(payload) - 1;

    // null esp
    status = esp32_send_binary_async(NULL, payload, payload_len, 500);
    TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, status);

    // null payload
    status = esp32_send_binary_async(&esp, NULL, payload_len, 500);
    TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, status);

    // 0 length
    status = esp32_send_binary_async(&esp, payload, 0, 500);
    TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, status);

    // length > max_length
    status = esp32_send_binary_async(&esp, payload, 10000, 500);
    TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, status);

    // 0 timeout
    status = esp32_send_binary_async(&esp, payload, payload_len, 0);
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
    esp.send_timeout_ms = 1000;
    esp.send_status = ESP32_SEND_TIMEOUT;
    esp.last_activity_ms = 3000;

    Esp32TaskStatus status = esp32_send_binary_async(&esp, payload, payload_len, 500);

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
    TEST_ASSERT_EQUAL(500, esp.send_timeout_ms);
    TEST_ASSERT_EQUAL(ESP32_SEND_PENDING, esp.send_status);
    TEST_ASSERT_EQUAL(6969, esp.last_activity_ms);
}

void GIVEN_esp_busy_WHEN_esp32_send_binary_async_called_THEN_ESP32_TASK_BUSY_returned()
{
    esp.state = ESP32_SENDING_BIN;
    uint8_t payload[] = "cafebabe";
    uint16_t payload_len = sizeof(payload) - 1;

    Esp32TaskStatus status = esp32_send_binary_async(&esp, payload, payload_len, 500);
    TEST_ASSERT_EQUAL(ESP32_TASK_BUSY, status);
}

void GIVEN_ESP32_AT_SENDING_state_WHEN_esp32_tick_called_AND_send_not_completed_THEN_no_transition_happen()
{
    uint8_t cmd[] = "AT+CIPSERVERMAXCONN?\r\n";
    uint16_t cmd_len = sizeof(cmd) - 1;

    HAL_GetTick_fake.return_val = 1000;

    TEST_ASSERT_EQUAL(ESP32_TASK_STARTED, esp32_send_at_command_async(&esp, cmd, cmd_len, 500));

    // partial send of cmd
    uart_write_fake.return_val = 4;
    HAL_GetTick_fake.return_val = 1100;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(4, esp.total_send);
    TEST_ASSERT_EQUAL(1100, esp.last_activity_ms);

    uint8_t *data_ptr = uart_write_fake.arg1_val;
    uint16_t data_len = uart_write_fake.arg2_val;

    TEST_ASSERT_EQUAL_PTR(esp.send_buffer, data_ptr);
    TEST_ASSERT_EQUAL(esp.send_length, data_len);
    TEST_ASSERT_EQUAL(1, uart_write_fake.call_count);
    TEST_ASSERT_EQUAL(ESP32_SENDING, esp.state);
}

void GIVEN_ESP32_SENDING_state_WHEN_esp32_tick_called_AND_send_completed_THEN_transitions_to_ESP32_IDLE_AND_response_status_set(void)
{
    uint8_t cmd[] = "AT+CIPSERVERMAXCONN?\r\n";
    uint16_t cmd_len = sizeof(cmd) - 1;

    HAL_GetTick_fake.return_val = 1000;

    TEST_ASSERT_EQUAL(ESP32_TASK_STARTED, esp32_send_at_command_async(&esp, cmd, cmd_len, 500));

    // partial send of cmd: 4/22 bytes send
    uart_write_fake.return_val = 4;
    HAL_GetTick_fake.return_val = 1100;

    esp32_tick(&esp);

    // send 18 remaining bytes of data
    uart_write_fake.return_val = 18;
    HAL_GetTick_fake.return_val = 1300;

    uint8_t *data_ptr = uart_write_fake.arg1_val;
    uint16_t data_len = uart_write_fake.arg2_val;

    TEST_ASSERT_EQUAL_PTR(esp.send_buffer, data_ptr);
    TEST_ASSERT_EQUAL(cmd_len, data_len);
    TEST_ASSERT_EQUAL(1, uart_write_fake.call_count);
    TEST_ASSERT_EQUAL(ESP32_SENDING, esp.state);
    TEST_ASSERT_EQUAL(ESP32_SEND_PENDING, esp.send_status);
    TEST_ASSERT_EQUAL(4, esp.total_send);

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(cmd_len, esp.total_send);
    TEST_ASSERT_EQUAL(1100, esp.last_activity_ms);

    data_ptr = uart_write_fake.arg1_val;
    data_len = uart_write_fake.arg2_val;

    TEST_ASSERT_EQUAL_PTR(esp.send_buffer + 4, data_ptr);
    TEST_ASSERT_EQUAL(18, data_len);
    TEST_ASSERT_EQUAL(2, uart_write_fake.call_count);
    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);
    TEST_ASSERT_EQUAL(ESP32_SEND_OK, esp.send_status);
    TEST_ASSERT_EQUAL(cmd_len, esp.total_send);
}

void GIVEN_ESP32_SENDING_state_WHEN_esp32_tick_called_AND_timeout_THEN_transitions_to_ESP32_IDLE_and_sets_ESP32_SEND_TIMEOUT()
{
    uint8_t cmd[] = "AT+CIPSERVERMAXCONN?\r\n";
    uint16_t cmd_len = sizeof(cmd) - 1;

    HAL_GetTick_fake.return_val = 1000;

    TEST_ASSERT_EQUAL(ESP32_TASK_STARTED, esp32_send_at_command_async(&esp, cmd, cmd_len, 500));

    // check timeout condition, but no timeout should happen
    uart_write_fake.return_val = 0;
    HAL_GetTick_fake.return_val = 1100;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_SENDING, esp.state);

    uint8_t *data_ptr = uart_write_fake.arg1_val;
    uint16_t data_len = uart_write_fake.arg2_val;

    TEST_ASSERT_EQUAL_PTR(esp.send_buffer, data_ptr);
    TEST_ASSERT_EQUAL(cmd_len, data_len);
    TEST_ASSERT_EQUAL(1, uart_write_fake.call_count);
    TEST_ASSERT_EQUAL(ESP32_SENDING, esp.state);
    TEST_ASSERT_EQUAL(ESP32_SEND_PENDING, esp.send_status);
    TEST_ASSERT_EQUAL(0, esp.total_send);
    TEST_ASSERT_EQUAL(1100, esp.last_activity_ms);

    uart_write_fake.return_val = 0;
    // exceeding 500ms timeout
    HAL_GetTick_fake.return_val = 1600;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_SENDING, esp.state);

    data_ptr = uart_write_fake.arg1_val;
    data_len = uart_write_fake.arg2_val;

    TEST_ASSERT_EQUAL_PTR(esp.send_buffer, data_ptr);
    TEST_ASSERT_EQUAL(cmd_len, data_len);
    TEST_ASSERT_EQUAL(2, uart_write_fake.call_count);
    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);
    TEST_ASSERT_EQUAL(ESP32_SEND_TIMEOUT, esp.send_status);
    TEST_ASSERT_EQUAL(0, esp.total_send);
    TEST_ASSERT_EQUAL(1100, esp.last_activity_ms);
}

static uint16_t uart_read_mock(Uart *uart, uint8_t *buffer, uint16_t length)
{
    if(!uart || !buffer || length == 0) return 0;

    uint16_t total_read = 0;
    for(total_read = 0; total_read < length; total_read++) {
        if(!circ_buffer_read(&uart->rx_buffer, buffer + total_read)) {
            break;
        }
    }
    return total_read;
}

void GIVEN_ESP32_RECEIVING_state_WHEN_esp32_tick_called_AND_ok_response_parsed_THEN_transitions_to_ESP32_IDLE(void)
{
    uint8_t at_response[] = "OK\r\n";
    uint16_t at_response_len = sizeof(at_response) - 1;
    for(int i = 0; i < at_response_len; i++) {
        circ_buffer_write(&uart.rx_buffer, at_response[i]);
    }

    uart_read_fake.custom_fake = uart_read_mock;

    TEST_ASSERT_EQUAL(ESP32_TASK_STARTED, esp32_receive_at_response_async(&esp, 1000));

    for(uint16_t i = 0; i < at_response_len - 1; i++) {
        esp32_tick(&esp);

        TEST_ASSERT_EQUAL(ESP32_RECEIVING, esp.state);
        TEST_ASSERT_EQUAL(i + 1, esp.response_length);
        TEST_ASSERT_EQUAL(ESP32_RESPONSE_PENDING, esp.response_status);
        TEST_ASSERT_EQUAL_UINT8_ARRAY(at_response, esp.response_buffer, i + 1);
    }

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);
    TEST_ASSERT_EQUAL(at_response_len, esp.response_length);
    TEST_ASSERT_EQUAL(ESP32_RESPONSE_OK, esp.response_status);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(at_response, esp.response_buffer, esp.response_length);
    TEST_ASSERT_EQUAL(at_response_len, uart_read_fake.call_count);
}

void GIVEN_ESP32_RECEIVING_state_WHEN_esp32_tick_called_AND_error_response_parsed_THEN_transitions_to_ESP32_IDLE(void)
{
    uint8_t at_response[] = "ERROR\r\n";
    uint16_t at_response_len = sizeof(at_response) - 1;
    for(int i = 0; i < at_response_len; i++) {
        circ_buffer_write(&uart.rx_buffer, at_response[i]);
    }

    uart_read_fake.custom_fake = uart_read_mock;

    TEST_ASSERT_EQUAL(ESP32_TASK_STARTED, esp32_receive_at_response_async(&esp, 1000));

    for(uint16_t i = 0; i < at_response_len - 1; i++) {
        esp32_tick(&esp);

        TEST_ASSERT_EQUAL(ESP32_RECEIVING, esp.state);
        TEST_ASSERT_EQUAL(i + 1, esp.response_length);
        TEST_ASSERT_EQUAL(ESP32_RESPONSE_PENDING, esp.response_status);
        TEST_ASSERT_EQUAL_UINT8_ARRAY(at_response, esp.response_buffer, i + 1);
    }

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);
    TEST_ASSERT_EQUAL(at_response_len, esp.response_length);
    TEST_ASSERT_EQUAL(ESP32_RESPONSE_ERROR, esp.response_status);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(at_response, esp.response_buffer, esp.response_length);
    TEST_ASSERT_EQUAL(at_response_len, uart_read_fake.call_count);
}

static uint16_t uart_infinite_read(Uart *uart, uint8_t *buffer, uint16_t length)
{
    if(!uart || !buffer || length == 0) return 0;

    for(uint16_t i = 0; i < length; i++) {
        buffer[i] = i;
    }
    return length;
}

void GIVEN_ESP32_RECEIVING_state_WHEN_esp32_tick_called_AND_read_max_amount_of_bytes_without_parsing_status_THEN_transitions_to_ESP32_IDLE_AND_response_overflow(void)
{
    uart_read_fake.custom_fake = uart_infinite_read;

    TEST_ASSERT_EQUAL(ESP32_TASK_STARTED, esp32_receive_at_response_async(&esp, 1000));

    for(uint16_t i = 0; i < ESP32_MAX_BUFFER_SIZE - 1; i++) {
        esp32_tick(&esp);

        TEST_ASSERT_EQUAL(ESP32_RECEIVING, esp.state);
        TEST_ASSERT_EQUAL(i + 1, esp.response_length);
        TEST_ASSERT_EQUAL(ESP32_RESPONSE_PENDING, esp.response_status);
    }

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);
    TEST_ASSERT_EQUAL(ESP32_RESPONSE_OVERFLOW, esp.response_status);
    TEST_ASSERT_EQUAL(ESP32_MAX_BUFFER_SIZE, esp.response_length);
}

void WHEN_esp32_send_binary_async_called_AND_binary_send_THEN_transitions_to_ESP32_IDLE()
{
    uint8_t uart_bytes[] = "OK\r\n\r\n>SEND OK\r\n";
    uint16_t uart_bytes_length = sizeof(uart_bytes) - 1;
    for(int i = 0; i < uart_bytes_length; i++) {
        circ_buffer_write(&uart.rx_buffer, uart_bytes[i]);
    }

    uart_read_fake.custom_fake = uart_read_mock;

    // init bin send
    TEST_ASSERT_EQUAL(ESP32_TASK_STARTED, esp32_send_binary_async(&esp, (uint8_t *)"Hello", 5, 1000));
    TEST_ASSERT_EQUAL(ESP32_INIT_BIN_SEND, esp.state);
    TEST_ASSERT_EQUAL(0, esp.cip_total_send);

    uint8_t cip_send[] = "AT+CIPSEND=5\r\n";
    uint16_t cip_send_len = sizeof(cip_send) - 1;
    uart_write_fake.return_val = cip_send_len;

    // cipsend
    esp32_tick(&esp);
    TEST_ASSERT_EQUAL(cip_send_len, esp.cip_total_send);
    TEST_ASSERT_EQUAL(cip_send_len, esp.cip_send_length);
    TEST_ASSERT_EQUAL(ESP32_WAITING_FOR_PROMPT, esp.state);

    for(uint16_t i = 0; i < 6; i++) {
        // wait for send prompt
        esp32_tick(&esp);

        TEST_ASSERT_EQUAL(ESP32_WAITING_FOR_PROMPT, esp.state);
    }

    esp32_tick(&esp);
    TEST_ASSERT_EQUAL(ESP32_SENDING_BIN, esp.state);

    uart_write_fake.return_val = 5;
    // sending bin 
    esp32_tick(&esp); 
    TEST_ASSERT_EQUAL(ESP32_RECEIVING_BIN_SEND_STATUS, esp.state);
    TEST_ASSERT_EQUAL(5, esp.total_send);

    for(uint16_t i = 0; i < 8; i++) {
        // receive send status
        esp32_tick(&esp);

        TEST_ASSERT_EQUAL(ESP32_RECEIVING_BIN_SEND_STATUS, esp.state);
    }

    esp32_tick(&esp);
    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);
    TEST_ASSERT_EQUAL(5, esp.send_length);
    TEST_ASSERT_EQUAL(ESP32_SEND_OK, esp.send_status);
}

void WHEN_esp32_receive_bin_async_called_AND_ipd_message_parsed_THEN_transitions_to_ESP32_IDLE()
{
    uint8_t uart_bytes[] = "asdf+IPD,8:cafebabeasdf";
    uint16_t uart_bytes_length = sizeof(uart_bytes) - 1;
    for(int i = 0; i < uart_bytes_length; i++) {
        circ_buffer_write(&uart.rx_buffer, uart_bytes[i]);
    }

    uart_read_fake.custom_fake = uart_read_mock;
    HAL_GetTick_fake.return_val = 2000;

    TEST_ASSERT_EQUAL(ESP32_TASK_STARTED, esp32_receive_bin_response_async(&esp, 1000));

    TEST_ASSERT_EQUAL(ESP32_RECEIVING_BIN, esp.state);
    TEST_ASSERT_EQUAL(0, esp.response_length);
    TEST_ASSERT_EQUAL(ESP32_RESPONSE_PENDING, esp.response_status);
    TEST_ASSERT_EQUAL(1000, esp.response_timeout_ms);
    TEST_ASSERT_EQUAL(2000, esp.last_activity_ms);

    for(uint16_t i = 0; i < 18; i++) {
        esp32_tick(&esp);

        TEST_ASSERT_EQUAL(ESP32_RECEIVING_BIN, esp.state);
    }

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(ESP32_IDLE, esp.state);
    TEST_ASSERT_EQUAL(ESP32_RESPONSE_OK, esp.response_status);
    uint8_t expected_response[] = "cafebabe";
    uint16_t expected_length = sizeof(expected_response) - 1;
    TEST_ASSERT_EQUAL(expected_length, esp.response_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_response, esp.response_buffer, expected_length);
}

int main() {
    UNITY_BEGIN();

    RUN_TEST(GIVEN_NULL_pointers_WHEN_esp32_init_called_THEN_false_returned);
    RUN_TEST(WHEN_esp32_init_called_THEN_fields_are_set);

    RUN_TEST(GIVEN_ESP32_IDLE_state_WHEN_esp32_send_at_command_async_called_THEN_ESP32_TASK_STARTED_returned_AND_transitioned_to_ESP32_SENDING_state);
    RUN_TEST(GIVEN_invalid_input_WHEN_esp32_send_at_command_async_called_THEN_ESP32_TASK_REJECTED_returned);
    RUN_TEST(GIVEN_esp_busy_WHEN_esp32_send_at_command_async_called_THEN_ESP32_TASK_BUSY_returned_AND_send_not_started);

    RUN_TEST(WHEN_esp32_send_binary_async_called_THEN_payload_is_set_AND_transitions_to_ESP32_INIT_BIN_SEND);
    RUN_TEST(GIVEN_invalid_inputs_WHEN_esp32_send_binary_async_called_THEN_ESP32_TASK_REJECTED_returned);
    RUN_TEST(GIVEN_esp_busy_WHEN_esp32_send_binary_async_called_THEN_ESP32_TASK_BUSY_returned);

    RUN_TEST(GIVEN_ESP32_AT_SENDING_state_WHEN_esp32_tick_called_AND_send_not_completed_THEN_no_transition_happen);
    RUN_TEST(GIVEN_ESP32_SENDING_state_WHEN_esp32_tick_called_AND_send_completed_THEN_transitions_to_ESP32_IDLE_AND_response_status_set);
    RUN_TEST(GIVEN_ESP32_RECEIVING_state_WHEN_esp32_tick_called_AND_ok_response_parsed_THEN_transitions_to_ESP32_IDLE);
    RUN_TEST(GIVEN_ESP32_RECEIVING_state_WHEN_esp32_tick_called_AND_error_response_parsed_THEN_transitions_to_ESP32_IDLE);
    RUN_TEST(GIVEN_ESP32_RECEIVING_state_WHEN_esp32_tick_called_AND_read_max_amount_of_bytes_without_parsing_status_THEN_transitions_to_ESP32_IDLE_AND_response_overflow);

    RUN_TEST(WHEN_esp32_send_binary_async_called_AND_binary_send_THEN_transitions_to_ESP32_IDLE);
    RUN_TEST(WHEN_esp32_receive_bin_async_called_AND_ipd_message_parsed_THEN_transitions_to_ESP32_IDLE);
    return UNITY_END();
}
