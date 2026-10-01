#include "circular_buffer.h"
#include "esp32.h"
#include "unity.h"
#include "fff.h"
#include <stddef.h>
#include <stdint.h>
#include <string.h>

DEFINE_FFF_GLOBALS;

static Esp32 esp;
static uint8_t tx_backing_buffer[1024];
static uint8_t rx_backing_buffer[1024];
static Uart uart;
static uint8_t dummy_command[] = "AT\r\n";

FAKE_VALUE_FUNC(uint32_t, HAL_GetTick);
FAKE_VALUE_FUNC(uint32_t, uart_write, Uart *, uint8_t *, uint16_t);
FAKE_VALUE_FUNC(uint32_t, uart_read, Uart *, uint8_t *, uint16_t);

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

static uint32_t uart_read_mock(Uart *uart, uint8_t *buffer, uint16_t length)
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

void GIVEN_ESP32_RECEIVING_state_WHEN_esp32_tick_called_AND_response_parsed_THEN_transitions_to_ESP32_IDLE(void)
{
    TEST_ASSERT_EQUAL(ESP32_TASK_STARTED, esp32_receive_at_response_async(&esp, 500));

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

// void GIVEN_invalid_input_WHEN_esp32_receive_at_response_called_THEN_ESP32_TASK_REJECTED_returned() {
//     esp32_init(&esp, &uart);
//
//     Esp32TaskStatus status = esp32_receive_at_response_async(NULL);
//     TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, status);
//
//     esp.modem = NULL;
//     status = esp32_receive_at_response_async(&esp);
//     TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, status);
// }
//
// void GIVEN_ESP32_STATE_ERROR_state_WHEN_esp32_receive_at_response_called_THEN_ESP32_TASK_REJECTED_returned() {
//     esp32_init(&esp, &uart);
//     esp.state = ESP32_STATE_ERROR;
//
//     Esp32TaskStatus status = esp32_receive_at_response_async(&esp);
//
//     TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, status);
// }
//
// void WHEN_esp32_receive_at_response_called_AND_serial_modem_receive_started_THEN_ESP32_TASK_STARTED_returned() {
//     esp32_init(&esp, &uart);
//     serial_modem_receive_fake.return_val = SERIAL_MODEM_TASK_STARTED;
//
//     Esp32TaskStatus status = esp32_receive_at_response_async(&esp);
//
//     TEST_ASSERT_EQUAL(ESP32_TASK_STARTED, status);
//     TEST_ASSERT_EQUAL(ESP32_AT_RECEIVING, esp.state);
//     TEST_ASSERT_EQUAL(ESP32_RESPONSE_PENDING, esp.response_status);
//     TEST_ASSERT_EQUAL_INT16(0, esp.response_length);
// }
//
// void WHEN_esp32_receive_at_response_AND_serial_modem_busy_THEN_returns_ESP32_TASK_BUSY() {
//     esp32_init(&esp, &uart);
//     serial_modem_receive_fake.return_val = SERIAL_MODEM_TASK_BUSY;
//
//     Esp32TaskStatus status = esp32_receive_at_response_async(&esp);
//
//     TEST_ASSERT_EQUAL(ESP32_TASK_BUSY, status);
// }
//
// void WHEN_esp32_receive_at_response_AND_serial_modem_task_rejected_THEN_returns_ESP32_TASK_REJECTED() {
//     esp32_init(&esp, &uart);
//     serial_modem_receive_fake.return_val = SERIAL_MODEM_TASK_REJECTED;
//
//     Esp32TaskStatus status = esp32_receive_at_response_async(&esp);
//
//     TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, status);
// }
//
// void WHEN_esp32_receive_at_response_called_AND_esp_not_in_ESP32_AT_IDLE_state_THEN_ESP32_TASK_BUSY_returned() {
//     esp32_init(&esp, &uart);
//     esp.state = ESP32_AT_SENDING;
//     serial_modem_receive_fake.return_val = SERIAL_MODEM_TASK_STARTED;
//
//     Esp32TaskStatus status = esp32_receive_at_response_async(&esp);
//
//     TEST_ASSERT_EQUAL(ESP32_TASK_BUSY, status);
// }
//
// void GIVEN_ESP32_AT_RECEIVING_state_WHEN_esp32_tick_called_AND_response_not_available_THEN_no_state_transition() {
//     esp32_init(&esp, &uart);
//
//     esp.state = ESP32_AT_RECEIVING;
//     serial_modem_is_response_available_fake.return_val = false;
//
//     esp32_tick(&esp);
//
//     TEST_ASSERT_EQUAL(1, serial_modem_is_response_available_fake.call_count);
//     TEST_ASSERT_EQUAL(ESP32_AT_RECEIVING, esp.state);
// }
//
// void GIVEN_ESP32_AT_INIT_BIN_SEND_state_WHEN_esp32_tick_called_AND_send_in_progress_THEN_no_state_transition() {
//     esp32_init(&esp, &uart);
//     esp.state = ESP32_AT_INIT_BIN_SEND;
//
//     serial_modem_is_send_complete_fake.return_val = false;
//
//     esp32_tick(&esp);
//     TEST_ASSERT_EQUAL(ESP32_AT_INIT_BIN_SEND, esp.state);
// }
//
// static bool serial_modem_send_timeout(const SerialModem *modem, SerialModemSendStatus *status) {
//     if(status != NULL) {
//         *status = SERIAL_MODEM_SEND_TIMEOUT;
//     }
//     return true;
// }
//
// static bool serial_modem_send_ok(const SerialModem *modem, SerialModemSendStatus *status) {
//     if(status != NULL) {
//         *status = SERIAL_MODEM_SEND_OK;
//     }
//     return true;
// }
//
// void GIVEN_ESP32_AT_INIT_BIN_SEND_state_WHEN_esp32_tick_called_AND_send_timeout_THEN_transitions_to_ESP32_AT_IDLE() {
//     esp32_init(&esp, &uart);
//     esp.state = ESP32_AT_INIT_BIN_SEND;
//
//     serial_modem_is_send_complete_fake.custom_fake = serial_modem_send_timeout;
//
//     esp32_tick(&esp);
//     TEST_ASSERT_EQUAL(ESP32_AT_IDLE, esp.state);
// }
//
// void GIVEN_ESP32_AT_INIT_BIN_SEND_state_WHEN_esp32_tick_called_AND_send_completed_THEN_transitions_to_ESP32_AT_WAITING_FOR_PROMPT() {
//     esp32_init(&esp, &uart);
//     esp.state = ESP32_AT_INIT_BIN_SEND;
//
//     serial_modem_is_send_complete_fake.custom_fake = serial_modem_send_ok;
//     serial_modem_receive_fake.return_val = SERIAL_MODEM_TASK_STARTED;
//
//     esp32_tick(&esp);
//     TEST_ASSERT_EQUAL(ESP32_AT_WAITING_FOR_PROMPT, esp.state);
// }
//
// void GIVEN_ESP32_AT_INIT_BIN_SEND_state_WHEN_esp32_tick_AND_receive_rejected_THEN_transitions_to_ESP32_AT_IDLE_state() {
//     esp32_init(&esp, &uart);
//     esp.state = ESP32_AT_INIT_BIN_SEND;
//
//     serial_modem_is_send_complete_fake.custom_fake = serial_modem_send_ok;
//     serial_modem_receive_fake.return_val = SERIAL_MODEM_TASK_REJECTED;
//
//     esp32_tick(&esp);
//     TEST_ASSERT_EQUAL(ESP32_AT_IDLE, esp.state);
//     TEST_ASSERT_EQUAL(ESP32_STATE_AT, esp.state);
// }
//
// void GIVEN_ESP32_AT_WAITING_FOR_PROMPT_state_WHEN_esp32_tick_called_AND_response_not_available_THEN_no_transition_happens() {
//     esp32_init(&esp, &uart);
//     esp.state = ESP32_AT_WAITING_FOR_PROMPT;
//
//     serial_modem_is_response_available_fake.return_val = false;
//
//     esp32_tick(&esp);
//     TEST_ASSERT_EQUAL(ESP32_AT_WAITING_FOR_PROMPT, esp.state);
// }
//
// static bool serial_modem_is_response_available_error(const SerialModem *modem, uint16_t *response_length, SerialModemResponseStatus *status) {
//     if(response_length != NULL) {
//         *response_length = 7;
//     }
//     if(status != NULL) {
//         *status = SERIAL_MODEM_RESPONSE_ERROR;
//     }
//     return true;
// }
//
// static bool serial_modem_is_response_available_ok(const SerialModem *modem, uint16_t *response_length, SerialModemResponseStatus *status) {
//     if(response_length != NULL) {
//         *response_length = 8;
//     }
//     if(status != NULL) {
//         *status = SERIAL_MODEM_RESPONSE_OK;
//     }
//     return true;
// }
//
// void GIVEN_ESP32_AT_WAITING_FOR_PROMPT_state_WHEN_esp32_tick_called_AND_serial_modem_returned_error_response_THEN_transitions_to_ESP32_AT_IDLE() {
//     esp32_init(&esp, &uart);
//     esp.state = ESP32_AT_WAITING_FOR_PROMPT;
//
//     serial_modem_is_response_available_fake.custom_fake = serial_modem_is_response_available_error;
//
//     esp32_tick(&esp);
//     TEST_ASSERT_EQUAL_UINT16(0, esp.response_length);
//     TEST_ASSERT_EQUAL(ESP32_STATE_AT, esp.state);
//     TEST_ASSERT_EQUAL(ESP32_AT_IDLE, esp.state);
// }
//
// void GIVEN_ESP32_AT_WAITING_FOR_PROMPT_state_WHEN_esp32_tick_called_AND_send_started_THEN_transitions_to_ESP32_AT_SENDING_BIN() {
//     esp32_init(&esp, &uart);
//     esp.state = ESP32_AT_WAITING_FOR_PROMPT;
//
//     serial_modem_is_response_available_fake.custom_fake = serial_modem_is_response_available_ok;
//     serial_modem_send_fake.return_val = SERIAL_MODEM_TASK_STARTED;
//
//     esp32_tick(&esp);
//     TEST_ASSERT_EQUAL(ESP32_STATE_AT, esp.state);
//     TEST_ASSERT_EQUAL(ESP32_AT_SENDING_BIN, esp.state);
// }
//
// void GIVEN_ESP32_AT_WAITING_FOR_PROMPT_state_WHEN_esp32_tick_called_AND_send_not_started_THEN_no_transtion_happens() {
//     esp32_init(&esp, &uart);
//     esp.state = ESP32_AT_WAITING_FOR_PROMPT;
//
//     serial_modem_is_response_available_fake.custom_fake = serial_modem_is_response_available_ok;
//     serial_modem_send_fake.return_val = SERIAL_MODEM_TASK_BUSY;
//
//     esp32_tick(&esp);
//     TEST_ASSERT_EQUAL(ESP32_STATE_AT, esp.state);
//     TEST_ASSERT_EQUAL(ESP32_AT_WAITING_FOR_PROMPT, esp.state);
// }
//
// void GIVEN_ESP32_AT_SENDING_BIN_state_WHEN_esp32_tick_called_AND_send_timeout_THEN_transitions_to_ESP32_AT_IDLE() {
//     esp32_init(&esp, &uart);
//     esp.state = ESP32_AT_SENDING_BIN;
//
//     serial_modem_is_send_complete_fake.custom_fake = serial_modem_send_timeout;
//
//     esp32_tick(&esp);
//     TEST_ASSERT_EQUAL(ESP32_STATE_AT, esp.state);
//     TEST_ASSERT_EQUAL(ESP32_AT_IDLE, esp.state);
// }
//
// void GIVEN_ESP32_AT_SENDING_BIN_state_WHEN_esp32_tick_called_AND_send_started_THEN_transitions_to_ESP32_AT_RECEIVING_BIN_SEND_STATUS() {
//     esp32_init(&esp, &uart);
//     esp.state = ESP32_AT_SENDING_BIN;
//
//     serial_modem_is_send_complete_fake.custom_fake = serial_modem_send_ok;
//     serial_modem_receive_fake.return_val = SERIAL_MODEM_TASK_STARTED;
//
//     esp32_tick(&esp);
//     TEST_ASSERT_EQUAL(ESP32_STATE_AT, esp.state);
//     TEST_ASSERT_EQUAL(ESP32_AT_RECEIVING_BIN_SEND_STATUS, esp.state);
// }
//
// void GIVEN_ESP32_AT_SENDING_BIN_state_WHEN_esp32_tick_called_AND_serial_receive_rejected_THEN_transitions_to_ESP32_AT_IDLE() {
//     esp32_init(&esp, &uart);
//     esp.state = ESP32_AT_SENDING_BIN;
//
//     serial_modem_is_send_complete_fake.custom_fake = serial_modem_send_ok;
//     serial_modem_receive_fake.return_val = SERIAL_MODEM_TASK_REJECTED;
//
//     esp32_tick(&esp);
//     TEST_ASSERT_EQUAL(ESP32_STATE_AT, esp.state);
//     TEST_ASSERT_EQUAL(ESP32_AT_IDLE, esp.state);
// }
//
// void GIVEN_ESP32_AT_RECEIVING_BIN_SEND_STATUS_state_WHEN_esp32_tick_called_AND_no_response_THEN_no_transtions_happens() {
//     esp32_init(&esp, &uart);
//     esp.state = ESP32_AT_RECEIVING_BIN_SEND_STATUS;
//
//     serial_modem_is_response_available_fake.return_val = false;
//
//     esp32_tick(&esp);
//     TEST_ASSERT_EQUAL(ESP32_STATE_AT, esp.state);
//     TEST_ASSERT_EQUAL(ESP32_AT_RECEIVING_BIN_SEND_STATUS, esp.state);
// }
//
// void GIVEN_ESP32_AT_RECEIVING_BIN_SEND_STATUS_state_WHEN_esp32_tick_called_AND_response_error_THEN_transitions_to_ESP32_AT_IDLE() {
//     esp32_init(&esp, &uart);
//     esp.state = ESP32_AT_RECEIVING_BIN_SEND_STATUS;
//
//     serial_modem_is_response_available_fake.custom_fake = serial_modem_is_response_available_error;
//
//     esp32_tick(&esp);
//     TEST_ASSERT_EQUAL_UINT16(0, esp.response_length);
//     TEST_ASSERT_EQUAL(ESP32_STATE_AT, esp.state);
//     TEST_ASSERT_EQUAL(ESP32_AT_IDLE, esp.state);
// }
//
// void GIVEN_ESP32_AT_RECEIVING_BIN_SEND_STATUS_state_WHEN_esp32_tick_called_AND_response_ok_THEN_transitions_to_ESP32_STATE_IDLE() {
//     esp32_init(&esp, &uart);
//     esp.state = ESP32_AT_RECEIVING_BIN_SEND_STATUS;
//
//     serial_modem_is_response_available_fake.custom_fake = serial_modem_is_response_available_ok;
//
//     esp32_tick(&esp);
//     TEST_ASSERT_EQUAL_UINT16(0, esp.response_length);
//     TEST_ASSERT_EQUAL(ESP32_STATE_AT, esp.state);
//     TEST_ASSERT_EQUAL(ESP32_AT_IDLE, esp.state);
// }
//
// void GIVEN_ESP32_AT_RECEIVING_BIN_state_WHEN_esp32_tick_called_AND_repsonse_not_available_THEN_no_transtions_happens() {
//     esp32_init(&esp, &uart);
//     esp.state = ESP32_AT_RECEIVING_BIN;
//
//     serial_modem_is_response_available_fake.return_val = false;
//
//     esp32_tick(&esp);
//     TEST_ASSERT_EQUAL(ESP32_STATE_AT, esp.state);
//     TEST_ASSERT_EQUAL(ESP32_AT_RECEIVING_BIN, esp.state);
// }
//
// static bool is_response_available_bin_payload(const SerialModem *modem, uint16_t *response_length, SerialModemResponseStatus *status) {
//
//     const char *ipd_response = "+IPD,8:cafebabe";
//
//     if(response_length != NULL) {
//         *response_length = strlen(ipd_response);
//     }
//     if(status != NULL) {
//         *status = SERIAL_MODEM_RESPONSE_OK;
//     }
//
//     return true;
// }
//
// static bool is_response_available_error_payload(const SerialModem *modem, uint16_t *respones_length, SerialModemResponseStatus *status) {
//
//     const char *ipd_response = "ERROR\r\n";
//
//     if(respones_length != NULL) {
//         *respones_length = strlen(ipd_response);
//     }
//     if(status != NULL) {
//         *status = SERIAL_MODEM_RESPONSE_ERROR;
//     }
//
//     return true;
// }
//
// void GIVEN_ESP32_AT_RECEIVING_BIN_state_WHEN_esp32_tick_called_AND_response_ok_THEN_transitions_to_ESP32_AT_IDLE() {
//     esp32_init(&esp, &uart);
//     esp.state = ESP32_AT_RECEIVING_BIN;
//     const char ipd_response[] = "+IPD,8:cafebabe";
//     memcpy(&esp.response_buffer, ipd_response, sizeof(ipd_response));
//
//     serial_modem_is_response_available_fake.custom_fake = is_response_available_bin_payload;
//
//     esp32_tick(&esp);
//     TEST_ASSERT_EQUAL(ESP32_STATE_AT, esp.state);
//     TEST_ASSERT_EQUAL(ESP32_AT_IDLE, esp.state);
// }
//
// void GIVEN_ESP32_AT_RECEIVING_BIN_state_WHEN_esp32_tick_called_AND_response_ok_THEN_response_is_parsed() {
//     esp32_init(&esp, &uart);
//     esp.state = ESP32_AT_RECEIVING_BIN;
//     memcpy(esp.response_buffer, "+IPD,8:cafebabe", 16);
//
//     serial_modem_is_response_available_fake.custom_fake = is_response_available_bin_payload;
//
//     esp32_tick(&esp);
//
//     TEST_ASSERT_EQUAL_UINT16(8, esp.response_length);
//     TEST_ASSERT_EQUAL_UINT8_ARRAY("cafebabe", esp.response_buffer, 8);
//     TEST_ASSERT_EQUAL(ESP32_RESPONSE_OK, esp.response_status);
//
//     TEST_ASSERT_EQUAL(ESP32_AT_IDLE, esp.state);
// }
//
// void GIVEN_ESP32_AT_RECEIVING_BIN_state_WHEN_esp32_tick_called_AND_response_error_THEN_response_is_parsed() {
//     esp32_init(&esp, &uart);
//     esp.state = ESP32_AT_RECEIVING_BIN;
//     memcpy(esp.response_buffer, "ERROR\r\n", 8);
//
//     serial_modem_is_response_available_fake.custom_fake = is_response_available_error_payload;
//
//     esp32_tick(&esp);
//
//     TEST_ASSERT_EQUAL_UINT16(7, esp.response_length);
//     TEST_ASSERT_EQUAL_UINT8_ARRAY("ERROR\r\n", esp.response_buffer, 7);
//     TEST_ASSERT_EQUAL(ESP32_RESPONSE_ERROR, esp.response_status);
//     TEST_ASSERT_EQUAL(ESP32_STATE_AT, esp.state);
//     TEST_ASSERT_EQUAL(ESP32_AT_IDLE, esp.state);
// }
//
// void GIVEN_invalid_input_WHEN_esp32_receive_bin_response_called_THEN_ESP32_TASK_REJECTED_returned() {
//     TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, esp32_receive_bin_response_async(NULL));
//
//     esp.modem = NULL;
//     TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, esp32_receive_bin_response_async(&esp));
// }
//
// void GIVEN_ESP32_STATE_ERROR_state_WHEN_esp32_receive_bin_response_called_THEN_ESP32_TASK_REJECTED_returned() {
//     esp.state = ESP32_STATE_ERROR;
//
//     TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, esp32_receive_bin_response_async(&esp));
// }
//
// void WHEN_esp32_receive_bin_response_called_AND_serial_modem_receive_started_THEN_ESP32_TASK_STARTED_returned_AND_response_info_reset() {
//     esp32_init(&esp, &uart);
//
//     esp.response_length = 16;
//     esp.response_status = ESP32_RESPONSE_OVERFLOW;
//
//     serial_modem_receive_fake.return_val = SERIAL_MODEM_TASK_STARTED;
//
//     Esp32TaskStatus status = esp32_receive_bin_response_async(&esp);
//
//     TEST_ASSERT_EQUAL(ESP32_TASK_STARTED, status);
//     TEST_ASSERT_EQUAL_UINT16(0, esp.response_length);
//     TEST_ASSERT_EQUAL(ESP32_RESPONSE_PENDING, esp.response_status);
// }
//
// void WHEN_esp32_receive_bin_response_called_AND_serial_modem_receive_busy_THEN_ESP32_TASK_BUSY_returned() {
//     esp32_init(&esp, &uart);
//
//     serial_modem_receive_fake.return_val = SERIAL_MODEM_TASK_BUSY;
//
//     Esp32TaskStatus status = esp32_receive_bin_response_async(&esp);
//
//     TEST_ASSERT_EQUAL(ESP32_TASK_BUSY, status);
// }
//
// void WHEN_esp32_receive_bin_response_called_AND_serial_modem_rejected_THEN_ESP32_TASK_REJECTED_returned() {
//     esp32_init(&esp, &uart);
//
//     serial_modem_receive_fake.return_val = SERIAL_MODEM_TASK_REJECTED;
//
//     Esp32TaskStatus status = esp32_receive_bin_response_async(&esp);
//
//     TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, status);
// }
//
// void WHEN_esp32_receive_bin_response_called_AND_esp_no_in_ESP32_AT_IDLE_state_THEN_ESP32_TASK_BUSY_returned() {
//     esp32_init(&esp, &uart);
//     esp.state = ESP32_AT_RECEIVING;
//
//     serial_modem_receive_fake.return_val = SERIAL_MODEM_TASK_STARTED;
//
//     Esp32TaskStatus status = esp32_receive_bin_response_async(&esp);
//
//     TEST_ASSERT_EQUAL(ESP32_TASK_BUSY, status);
// }
//
// void GIVEN_invalid_args_WHEN_esp32_is_send_complete_called_THEN_false_returned() {
//     TEST_ASSERT_FALSE(esp32_is_send_complete(NULL, NULL));
//
//     esp32_init(&esp, &uart);
//     esp.state = ESP32_STATE_AT;
//     esp.state = ESP32_AT_SENDING;
//     TEST_ASSERT_FALSE(esp32_is_send_complete(&esp, NULL));
//
//     esp32_init(&esp, &uart);
//     esp.state = ESP32_STATE_ERROR;
//     esp.state = ESP32_AT_IDLE;
//     TEST_ASSERT_FALSE(esp32_is_send_complete(&esp, NULL));
// }
//
// void GIVEN_ESP32_AT_STATE_state_AND_ESP32_AT_IDLE_state_WHEN_esp32_is_send_complete_called_THEN_true_returned_AND_send_status() {
//     esp32_init(&esp, &uart);
//     esp.send_status = ESP32_SEND_TIMEOUT;
//
//     Esp32SendStatus status;
//     TEST_ASSERT_TRUE(esp32_is_send_complete(&esp, &status));
//     TEST_ASSERT_EQUAL(ESP32_SEND_TIMEOUT, status);
//
//     TEST_ASSERT_TRUE(esp32_is_send_complete(&esp, NULL));
// }
//
// void GIVEN_invalid_args_WHEN_esp32_is_response_ready_called_THEN_false_returned() {
//     TEST_ASSERT_FALSE(esp32_is_response_ready(NULL, NULL));
//
//     esp32_init(&esp, &uart);
//     esp.state = ESP32_STATE_AT;
//     esp.state = ESP32_AT_SENDING;
//     TEST_ASSERT_FALSE(esp32_is_response_ready(&esp, NULL));
//
//     esp32_init(&esp, &uart);
//     esp.state = ESP32_STATE_ERROR;
//     esp.state = ESP32_AT_IDLE;
//     TEST_ASSERT_FALSE(esp32_is_response_ready(&esp, NULL));
// }
//
// void GIVEN_ESP32_AT_STATE_state_AND_ESP32_AT_IDLE_state_WHEN_esp32_is_response_ready_called_THEN_true_returned_AND_send_status() {
//     esp32_init(&esp, &uart);
//     esp.response_status = ESP32_RESPONSE_TIMEOUT;
//
//     Esp32ResponseStatus status;
//     TEST_ASSERT_TRUE(esp32_is_response_ready(&esp, &status));
//     TEST_ASSERT_EQUAL(ESP32_RESPONSE_TIMEOUT, status);
//
//     TEST_ASSERT_TRUE(esp32_is_response_ready(&esp, NULL));
// }
//
// void GIVEN_invalid_args_WHEN_esp32_get_response_called_THEN_false_returned() {
//     TEST_ASSERT_FALSE(esp32_get_response(NULL, NULL, 10, NULL));
//
//     esp32_init(&esp, &uart);
//     esp.state = ESP32_STATE_AT;
//     esp.state = ESP32_AT_SENDING;
//     TEST_ASSERT_FALSE(esp32_get_response(&esp, NULL, 10, NULL));
//
//     esp32_init(&esp, &uart);
//     esp.state = ESP32_STATE_ERROR;
//     esp.state = ESP32_AT_IDLE;
//     TEST_ASSERT_FALSE(esp32_get_response(&esp, NULL, 10, NULL));
//
//     esp32_init(&esp, &uart);
//     esp.state = ESP32_STATE_AT;
//     esp.state = ESP32_AT_IDLE;
//     TEST_ASSERT_FALSE(esp32_get_response(&esp, NULL, 0, NULL));
// }
//
// void GIVEN_ESP32_AT_STATE_state_AND_ESP32_AT_IDLE_state_WHEN_esp32_get_response_called_THEN_true_returned_AND_response_and_response_length_returned() {
//     esp32_init(&esp, &uart);
//     esp.state = ESP32_STATE_AT;
//     esp.state = ESP32_AT_IDLE;
//
//
//     char response[] = "cafebabe";
//     size_t response_length = strlen(response);
//     esp.response_length = response_length;
//     memcpy(esp.response_buffer, response, response_length);
//
//     uint8_t actual_response[1024];
//     uint16_t actual_length;
//     TEST_ASSERT_TRUE(esp32_get_response(&esp, actual_response, 1024, &actual_length));
//     TEST_ASSERT_EQUAL_UINT8_ARRAY(response, actual_response, response_length);
//     TEST_ASSERT_EQUAL_UINT16(response_length, actual_length);
// }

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
    // RUN_TEST(GIVEN_ESP32_RECEIVING_state_WHEN_esp32_tick_called_AND_response_ok_THEN_transitions_to_ESP32_IDLE);
    // RUN_TEST(GIVEN_ESP32_AT_RECEIVING_state_WHEN_esp32_tick_called_AND_response_not_available_THEN_no_state_transition);
    //
    // RUN_TEST(GIVEN_ESP32_AT_INIT_BIN_SEND_state_WHEN_esp32_tick_called_AND_send_in_progress_THEN_no_state_transition);
    // RUN_TEST(GIVEN_ESP32_AT_INIT_BIN_SEND_state_WHEN_esp32_tick_called_AND_send_timeout_THEN_transitions_to_ESP32_AT_IDLE);
    // RUN_TEST(GIVEN_ESP32_AT_INIT_BIN_SEND_state_WHEN_esp32_tick_called_AND_send_completed_THEN_transitions_to_ESP32_AT_WAITING_FOR_PROMPT);
    // RUN_TEST(GIVEN_ESP32_AT_INIT_BIN_SEND_state_WHEN_esp32_tick_AND_receive_rejected_THEN_transitions_to_ESP32_AT_IDLE_state);
    //
    // RUN_TEST(GIVEN_ESP32_AT_WAITING_FOR_PROMPT_state_WHEN_esp32_tick_called_AND_response_not_available_THEN_no_transition_happens);
    // RUN_TEST(GIVEN_ESP32_AT_WAITING_FOR_PROMPT_state_WHEN_esp32_tick_called_AND_serial_modem_returned_error_response_THEN_transitions_to_ESP32_AT_IDLE);
    // RUN_TEST(GIVEN_ESP32_AT_WAITING_FOR_PROMPT_state_WHEN_esp32_tick_called_AND_send_started_THEN_transitions_to_ESP32_AT_SENDING_BIN);
    //
    // RUN_TEST(GIVEN_ESP32_AT_WAITING_FOR_PROMPT_state_WHEN_esp32_tick_called_AND_send_not_started_THEN_no_transtion_happens);
    // RUN_TEST(GIVEN_ESP32_AT_SENDING_BIN_state_WHEN_esp32_tick_called_AND_send_timeout_THEN_transitions_to_ESP32_AT_IDLE);
    // RUN_TEST(GIVEN_ESP32_AT_SENDING_BIN_state_WHEN_esp32_tick_called_AND_send_started_THEN_transitions_to_ESP32_AT_RECEIVING_BIN_SEND_STATUS);
    // RUN_TEST(GIVEN_ESP32_AT_SENDING_BIN_state_WHEN_esp32_tick_called_AND_serial_receive_rejected_THEN_transitions_to_ESP32_AT_IDLE);
    //
    // RUN_TEST(GIVEN_ESP32_AT_RECEIVING_BIN_SEND_STATUS_state_WHEN_esp32_tick_called_AND_no_response_THEN_no_transtions_happens);
    // RUN_TEST(GIVEN_ESP32_AT_RECEIVING_BIN_SEND_STATUS_state_WHEN_esp32_tick_called_AND_response_error_THEN_transitions_to_ESP32_AT_IDLE);
    // RUN_TEST(GIVEN_ESP32_AT_RECEIVING_BIN_SEND_STATUS_state_WHEN_esp32_tick_called_AND_response_ok_THEN_transitions_to_ESP32_STATE_IDLE);
    // RUN_TEST(GIVEN_ESP32_AT_RECEIVING_BIN_SEND_STATUS_state_WHEN_esp32_tick_called_AND_response_ok_THEN_transitions_to_ESP32_STATE_IDLE);
    //
    // RUN_TEST(GIVEN_ESP32_AT_RECEIVING_BIN_state_WHEN_esp32_tick_called_AND_repsonse_not_available_THEN_no_transtions_happens);
    // RUN_TEST(GIVEN_ESP32_AT_RECEIVING_BIN_state_WHEN_esp32_tick_called_AND_response_ok_THEN_transitions_to_ESP32_AT_IDLE);
    // RUN_TEST(GIVEN_ESP32_AT_RECEIVING_BIN_state_WHEN_esp32_tick_called_AND_response_ok_THEN_response_is_parsed);
    // RUN_TEST(GIVEN_ESP32_AT_RECEIVING_BIN_state_WHEN_esp32_tick_called_AND_response_error_THEN_response_is_parsed);
    //
    // RUN_TEST(GIVEN_invalid_input_WHEN_esp32_receive_at_response_called_THEN_ESP32_TASK_REJECTED_returned);
    // RUN_TEST(GIVEN_ESP32_STATE_ERROR_state_WHEN_esp32_receive_at_response_called_THEN_ESP32_TASK_REJECTED_returned);
    // RUN_TEST(WHEN_esp32_receive_at_response_called_AND_serial_modem_receive_started_THEN_ESP32_TASK_STARTED_returned);
    // RUN_TEST(WHEN_esp32_receive_at_response_AND_serial_modem_busy_THEN_returns_ESP32_TASK_BUSY);
    // RUN_TEST(WHEN_esp32_receive_at_response_AND_serial_modem_task_rejected_THEN_returns_ESP32_TASK_REJECTED);
    // RUN_TEST(WHEN_esp32_receive_at_response_called_AND_esp_not_in_ESP32_AT_IDLE_state_THEN_ESP32_TASK_BUSY_returned);
    //
    // RUN_TEST(GIVEN_invalid_input_WHEN_esp32_receive_bin_response_called_THEN_ESP32_TASK_REJECTED_returned);
    // RUN_TEST(GIVEN_ESP32_STATE_ERROR_state_WHEN_esp32_receive_bin_response_called_THEN_ESP32_TASK_REJECTED_returned);
    // RUN_TEST(WHEN_esp32_receive_bin_response_called_AND_serial_modem_receive_started_THEN_ESP32_TASK_STARTED_returned_AND_response_info_reset);
    // RUN_TEST(WHEN_esp32_receive_bin_response_called_AND_serial_modem_receive_busy_THEN_ESP32_TASK_BUSY_returned);
    // RUN_TEST(WHEN_esp32_receive_bin_response_called_AND_serial_modem_rejected_THEN_ESP32_TASK_REJECTED_returned);
    // RUN_TEST(WHEN_esp32_receive_bin_response_called_AND_esp_no_in_ESP32_AT_IDLE_state_THEN_ESP32_TASK_BUSY_returned);
    //
    // RUN_TEST(GIVEN_invalid_args_WHEN_esp32_is_send_complete_called_THEN_false_returned);
    // RUN_TEST(GIVEN_ESP32_AT_STATE_state_AND_ESP32_AT_IDLE_state_WHEN_esp32_is_send_complete_called_THEN_true_returned_AND_send_status);
    // RUN_TEST(GIVEN_invalid_args_WHEN_esp32_is_response_ready_called_THEN_false_returned);
    // RUN_TEST(GIVEN_ESP32_AT_STATE_state_AND_ESP32_AT_IDLE_state_WHEN_esp32_is_response_ready_called_THEN_true_returned_AND_send_status);
    //
    // RUN_TEST(GIVEN_invalid_args_WHEN_esp32_get_response_called_THEN_false_returned);
    // RUN_TEST(GIVEN_ESP32_AT_STATE_state_AND_ESP32_AT_IDLE_state_WHEN_esp32_get_response_called_THEN_true_returned_AND_response_and_response_length_returned);

    return UNITY_END();
}
