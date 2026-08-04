#include "esp32.h"
#include "unity.h"
#include "fff.h"

DEFINE_FFF_GLOBALS;

FAKE_VOID_FUNC(serial_modem_tick, SerialModem *);
FAKE_VALUE_FUNC(SerialModemTaskStatus, serial_modem_send, SerialModem *, const uint8_t *, const uint16_t);
FAKE_VALUE_FUNC(SerialModemTaskStatus, serial_modem_receive, SerialModem *, uint8_t *, const uint16_t, ResponseStatusParser);
FAKE_VALUE_FUNC(bool, serial_modem_is_send_complete, const SerialModem *, SerialModemSendStatus *);
FAKE_VALUE_FUNC(bool, serial_modem_is_response_available, const SerialModem *, uint16_t *, SerialModemResponseStatus *);

static Esp32 esp;
static SerialModem dummy_modem;
static uint8_t dummy_command[] = "AT\r\n";

static bool custom_is_send_complete_ok(const SerialModem *modem, SerialModemSendStatus *status) {
    if (status != NULL) {
        *status = SERIAL_MODEM_SEND_OK;
    }
    return true;
}

static bool custom_is_response_available_ok(const SerialModem *modem, uint16_t *length, SerialModemResponseStatus *status) {
    if (length != NULL) {
        *length = 4; // Mock response length
    }
    if (status != NULL) {
        *status = SERIAL_MODEM_RESPONSE_OK;
    }
    return true;
}

void setUp(void) {
    RESET_FAKE(serial_modem_tick);
    RESET_FAKE(serial_modem_send);
    RESET_FAKE(serial_modem_receive);
    RESET_FAKE(serial_modem_is_send_complete);
    RESET_FAKE(serial_modem_is_response_available);

    memset(&esp, 0, sizeof(Esp32));
    memset(&dummy_modem, 0, sizeof(SerialModem));
}

void tearDown(void) {
}


void test_esp32_init_validates_null_pointers(void) {
    bool result = esp32_init(NULL, &dummy_modem);
    TEST_ASSERT_FALSE(result);

    result = esp32_init(&esp, NULL);
    TEST_ASSERT_FALSE(result);
}

void test_esp32_init_sets_initial_state(void) {
    bool result = esp32_init(&esp, &dummy_modem);
    
    TEST_ASSERT_TRUE(result);
    TEST_ASSERT_EQUAL_PTR(&dummy_modem, esp.modem);
    
    TEST_ASSERT_EQUAL(ESP32_STATE_AT, esp.state);
    TEST_ASSERT_EQUAL(ESP32_AT_IDLE, esp.at_state);
    TEST_ASSERT_EQUAL(0, esp.response_length);
    TEST_ASSERT_EQUAL(ESP32_STATUS_UNAVAILABLE, esp.response_status);

    TEST_ASSERT_EQUAL_PTR(NULL, esp.bin_payload);
    TEST_ASSERT_EQUAL(0, esp.bin_payload_length);
}

void test_esp32_send_at_command_validates_input() {
    Esp32Status result = esp32_send_at_command(NULL, "AT\r\n", 4);

    TEST_ASSERT_EQUAL(ESP32_STATUS_INVALID_ARG, result);

    result = esp32_send_at_command(&esp, NULL, 15);
    TEST_ASSERT_EQUAL(ESP32_STATUS_INVALID_ARG, result);

    result = esp32_send_at_command(&esp, "AT\r\n", 0);
    TEST_ASSERT_EQUAL(ESP32_STATUS_INVALID_ARG, result);
}

void test_esp32_send_at_command_success(void) {
    esp32_init(&esp, &dummy_modem);
    
    // Arrange: Mock the modem to immediately start the task
    serial_modem_send_fake.return_val = SERIAL_MODEM_TASK_STARTED;

    // Act
    Esp32Status status = esp32_send_at_command(&esp, dummy_command, sizeof(dummy_command));

    // Assert
    TEST_ASSERT_EQUAL(ESP32_STATUS_OK, status);
    
    // Validates state transition to ESP32_AT_SENDING[cite: 7]
    TEST_ASSERT_EQUAL(ESP32_AT_SENDING, esp.at_state);
    
    // Validates the modem received the exact payload
    TEST_ASSERT_EQUAL(1, serial_modem_send_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(dummy_command, serial_modem_send_fake.arg1_val);
}

void test_esp32_send_at_command_returns_invalid_state() {
    esp32_init(&esp, &dummy_modem);
    esp.state = ESP32_STATE_ERROR;

    Esp32Status status = esp32_send_at_command(&esp, "AT\r\n", 4);

    TEST_ASSERT_EQUAL(ESP32_STATUS_INVALID_STATE, status);
}

void test_esp32_send_at_command_resets_response_data() {
    esp32_init(&esp, &dummy_modem);
    esp.response_length = 10;

    serial_modem_send_fake.return_val = SERIAL_MODEM_TASK_STARTED;

    esp32_send_at_command(&esp, dummy_command, sizeof(dummy_command));
    TEST_ASSERT_EQUAL_UINT16(0, esp.response_length);
    TEST_ASSERT_EQUAL(ESP32_STATUS_PENDING, esp.response_status);
}

void test_esp32_send_at_command_returns_pending_when_modem_busy(void) {
    esp32_init(&esp, &dummy_modem);
    
    // Arrange: Mock the modem to report it is busy
    serial_modem_send_fake.return_val = SERIAL_MODEM_TASK_BUSY;

    // Act
    Esp32Status status = esp32_send_at_command(&esp, dummy_command, sizeof(dummy_command));

    // Assert: Validates that a busy modem returns ESP32_STATUS_PENDING[cite: 7]
    TEST_ASSERT_EQUAL(ESP32_STATUS_PENDING, status);
    TEST_ASSERT_EQUAL(ESP32_AT_IDLE, esp.at_state); // State should not transition
}

void test_esp32_send_binary_validates_input() {
    esp32_init(&esp, &dummy_modem);

    Esp32Status status;
    uint8_t *payload = "cafebabe";

    status = esp32_send_binary(NULL, payload, 8);
    TEST_ASSERT_EQUAL(ESP32_STATUS_INVALID_ARG, status);

    status = esp32_send_binary(&esp, NULL, 8);
    TEST_ASSERT_EQUAL(ESP32_STATUS_INVALID_ARG, status);

    status = esp32_send_binary(&esp, payload, 0);
    TEST_ASSERT_EQUAL(ESP32_STATUS_INVALID_ARG, status);

    esp.modem = NULL;
    status = esp32_send_binary(&esp, payload, 8);
    TEST_ASSERT_EQUAL(ESP32_STATUS_INVALID_ARG, status);
}

void test_esp32_send_binary_validates_state() {
    esp32_init(&esp, &dummy_modem);
    esp.state = ESP32_STATE_ERROR;

    Esp32Status status;

    status = esp32_send_binary(&esp, "cafebabe", 8);
    TEST_ASSERT_EQUAL(ESP32_STATUS_INVALID_STATE, status);
}

void test_esp32_send_binary_sets_bin_payload_if_send_scheduled() {
    esp32_init(&esp, &dummy_modem);

    uint8_t *payload = "cafebabe";
    serial_modem_send_fake.return_val = SERIAL_MODEM_TASK_STARTED;

    Esp32Status status = esp32_send_binary(&esp, payload, 8);

    TEST_ASSERT_EQUAL(ESP32_AT_INIT_BIN_SEND, esp.at_state);
    TEST_ASSERT_EQUAL_UINT8_ARRAY("cafebabe", esp.bin_payload, 8);
    TEST_ASSERT_EQUAL_UINT8_ARRAY("AT+CIPSEND=8\r\n", esp.cip_send_buffer, 14);
    TEST_ASSERT_EQUAL_UINT16(8, esp.bin_payload_length);
    TEST_ASSERT_EQUAL(ESP32_STATUS_OK, status);
}

void test_esp32_send_binary_returns_pending_if_modem_busy() {
    esp32_init(&esp, &dummy_modem);

    serial_modem_send_fake.return_val = SERIAL_MODEM_TASK_BUSY;
    uint8_t *payload = "cafebabe";

    Esp32Status status = esp32_send_binary(&esp, payload, 8);

    TEST_ASSERT_EQUAL(ESP32_STATUS_PENDING, status);
}

void test_esp32_send_binary_returns_invalid_arg_if_modem_rejected_send() {
    esp32_init(&esp, &dummy_modem);

    serial_modem_send_fake.return_val = SERIAL_MODEM_TASK_REJECTED;
    uint8_t *payload = "cafebabe";

    Esp32Status status = esp32_send_binary(&esp, payload, 8);

    TEST_ASSERT_EQUAL(ESP32_STATUS_INVALID_ARG, status);
}

void test_esp32_tick_stays_at_sending_if_send_pending() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_SENDING;

    serial_modem_is_send_complete_fake.return_val = false;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(1, serial_modem_is_send_complete_fake.call_count);
    TEST_ASSERT_EQUAL(0, serial_modem_receive_fake.call_count);
    
    TEST_ASSERT_EQUAL(ESP32_AT_SENDING, esp.at_state);
}

void test_esp32_tick_transitions_from_sending_to_receiving(void) {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_SENDING; // Manually force state for unit testing

    // Arrange: Mock send complete to true/OK, and receive to STARTED
    serial_modem_is_send_complete_fake.custom_fake = custom_is_send_complete_ok;
    serial_modem_receive_fake.return_val = SERIAL_MODEM_TASK_STARTED;

    // Act
    esp32_tick(&esp);

    // Assert
    TEST_ASSERT_EQUAL(1, serial_modem_tick_fake.call_count);
    TEST_ASSERT_EQUAL(1, serial_modem_is_send_complete_fake.call_count);
    TEST_ASSERT_EQUAL(1, serial_modem_receive_fake.call_count);
    
    // Validates state transitions to receiving after sending completes successfully[cite: 7]
    TEST_ASSERT_EQUAL(ESP32_AT_RECEIVING, esp.at_state);
}

void test_esp32_tick_transitions_from_sending_to_idle(void) {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_SENDING; // Manually force state for unit testing

    // Arrange: Mock send complete to true/OK, and receive to STARTED
    serial_modem_is_send_complete_fake.custom_fake = custom_is_send_complete_ok;
    serial_modem_receive_fake.return_val = SERIAL_MODEM_TASK_REJECTED;

    // Act
    esp32_tick(&esp);

    // Assert
    TEST_ASSERT_EQUAL(1, serial_modem_tick_fake.call_count);
    TEST_ASSERT_EQUAL(1, serial_modem_is_send_complete_fake.call_count);
    TEST_ASSERT_EQUAL(1, serial_modem_receive_fake.call_count);
    
    // Validates state transitions to receiving after sending completes successfully[cite: 7]
    TEST_ASSERT_EQUAL(ESP32_AT_IDLE, esp.at_state);
}

void test_esp32_tick_transitions_from_receiving_to_ready(void) {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_RECEIVING; // Manually force state

    // Arrange: Mock response availability
    serial_modem_is_response_available_fake.custom_fake = custom_is_response_available_ok;

    // Act
    esp32_tick(&esp);

    // Assert
    TEST_ASSERT_EQUAL(1, serial_modem_is_response_available_fake.call_count);
    
    // Validates successful response reading logic[cite: 7]
    TEST_ASSERT_EQUAL(ESP32_AT_RESPONSE_READY, esp.at_state);
    TEST_ASSERT_EQUAL(4, esp.response_length);
    TEST_ASSERT_EQUAL(ESP32_STATUS_OK, esp.response_status);
}

void test_esp32_receive_at_response_validates_input() {
    esp32_init(&esp, &dummy_modem);

    uint8_t *response = NULL;
    uint16_t length;

    Esp32Status status = esp32_receive_at_response(NULL, &response, &length);
    TEST_ASSERT_EQUAL(ESP32_STATUS_INVALID_ARG, status);

    status = esp32_receive_at_response(&esp, NULL, &length);
    TEST_ASSERT_EQUAL(ESP32_STATUS_INVALID_ARG, status);

    status = esp32_receive_at_response(&esp, &response, NULL);
    TEST_ASSERT_EQUAL(ESP32_STATUS_INVALID_ARG, status);

    esp.modem = NULL;
    status = esp32_receive_at_response(&esp, &response, &length);
    TEST_ASSERT_EQUAL(ESP32_STATUS_INVALID_ARG, status);

    esp32_init(&esp, &dummy_modem);
    status = esp32_receive_at_response(&esp, &response, &length);

    TEST_ASSERT_NOT_EQUAL(ESP32_STATUS_INVALID_ARG, status);
}

void test_esp32_receive_at_response_validates_state() {
    esp32_init(&esp, &dummy_modem);
    esp.state = ESP32_STATE_ERROR;

    uint8_t *response = NULL;
    uint16_t length;

    Esp32Status status = esp32_receive_at_response(&esp, &response, &length);

    TEST_ASSERT_EQUAL(ESP32_STATUS_INVALID_STATE, status);
}

void test_esp32_receive_at_response_returns_response_if_response_ready() {
    esp32_init(&esp, &dummy_modem);
    memcpy(esp.response_buffer, "OK\r\n", 5);
    esp.at_state = ESP32_AT_RESPONSE_READY;
    esp.response_length = 4;
    esp.response_status = ESP32_STATUS_OK;

    uint8_t *response = NULL;
    uint16_t length;

    Esp32Status status = esp32_receive_at_response(&esp, &response, &length);

    TEST_ASSERT_EQUAL(ESP32_STATUS_OK, status);
    TEST_ASSERT_EQUAL_UINT8_ARRAY("OK\r\n", response, 4);
    TEST_ASSERT_EQUAL_UINT8(4, length);
}

void test_esp32_receive_at_response_returns_status_pending() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_SENDING;

    uint8_t *response = NULL;
    uint16_t length = 0;

    Esp32Status status = esp32_receive_at_response(&esp, &response, &length);

    TEST_ASSERT_EQUAL(ESP32_STATUS_PENDING, status);
    TEST_ASSERT_EQUAL_PTR(NULL, response);
    TEST_ASSERT_EQUAL_UINT8(0, length);
}

void test_esp32_tick_stays_at_receiveing_if_response_not_available() {
    esp32_init(&esp, &dummy_modem);

    esp.at_state = ESP32_AT_RECEIVING;
    serial_modem_is_response_available_fake.return_val = false;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(1, serial_modem_is_response_available_fake.call_count);
    TEST_ASSERT_EQUAL(ESP32_AT_RECEIVING, esp.at_state);
}

void test_esp32_tick_stays_at_init_bin_send_if_send_in_progress() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_INIT_BIN_SEND;

    serial_modem_is_send_complete_fake.return_val = false;

    esp32_tick(&esp);
    TEST_ASSERT_EQUAL(ESP32_AT_INIT_BIN_SEND, esp.at_state);
}

static bool serial_modem_send_timeout(SerialModem *modem, SerialModemSendStatus *status) {
    if(status != NULL) {
        *status = SERIAL_MODEM_SEND_TIMEOUT;
    }
    return true;
}

static bool serial_modem_send_ok(SerialModem *modem, SerialModemSendStatus *status) {
    if(status != NULL) {
        *status = SERIAL_MODEM_SEND_OK;
    }
    return true;
}

void test_esp32_tick_resets_to_at_idle_if_init_bin_send_timeout() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_INIT_BIN_SEND;

    serial_modem_is_send_complete_fake.custom_fake = serial_modem_send_timeout;

    esp32_tick(&esp);
    TEST_ASSERT_EQUAL(ESP32_AT_IDLE, esp.at_state);
}

void test_esp32_tick_transitions_to_waiting_for_prompt_if_send_cip_command() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_INIT_BIN_SEND;

    serial_modem_is_send_complete_fake.custom_fake = serial_modem_send_ok;
    serial_modem_receive_fake.return_val = SERIAL_MODEM_TASK_STARTED;

    esp32_tick(&esp);
    TEST_ASSERT_EQUAL(ESP32_AT_WAITING_FOR_PROMPT, esp.at_state);
}

void test_esp32_tick_transitions_to_state_error_if_send_rejected() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_INIT_BIN_SEND;

    serial_modem_is_send_complete_fake.custom_fake = serial_modem_send_ok;
    serial_modem_receive_fake.return_val = SERIAL_MODEM_TASK_REJECTED;

    esp32_tick(&esp);
    TEST_ASSERT_EQUAL(ESP32_AT_IDLE, esp.at_state);
    TEST_ASSERT_EQUAL(ESP32_STATE_ERROR, esp.state);
}

void test_esp32_tick_stays_at_waiting_for_prompt_if_response_not_yet_available() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_WAITING_FOR_PROMPT;

    serial_modem_is_response_available_fake.return_val = false;

    esp32_tick(&esp);
    TEST_ASSERT_EQUAL(ESP32_AT_WAITING_FOR_PROMPT, esp.at_state);
}

static bool serial_modem_is_response_available_error(const SerialModem *modem, uint16_t *response_length, SerialModemResponseStatus *status) {
    if(response_length != NULL) {
        *response_length = 7;
    }
    if(status != NULL) {
        *status = SERIAL_MODEM_RESPONSE_ERROR;
    }
    return true;
}

static bool serial_modem_is_response_available_ok(const SerialModem *modem, uint16_t *response_length, SerialModemResponseStatus *status) {
    if(response_length != NULL) {
        *response_length = 8;
    }
    if(status != NULL) {
        *status = SERIAL_MODEM_RESPONSE_OK;
    }
    return true;
}

void test_esp32_tick_transitions_to_error_state_if_waiting_for_prompt_response_not_ok() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_WAITING_FOR_PROMPT;

    serial_modem_is_response_available_fake.custom_fake = serial_modem_is_response_available_error;

    esp32_tick(&esp);
    TEST_ASSERT_EQUAL_UINT16(0, esp.response_length);
    TEST_ASSERT_EQUAL(ESP32_STATE_ERROR, esp.state);
    TEST_ASSERT_EQUAL(ESP32_AT_IDLE, esp.at_state);
}

void test_esp32_tick_transitions_to_sending_bin_if_started_sending_bin_payload() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_WAITING_FOR_PROMPT;

    serial_modem_is_response_available_fake.custom_fake = serial_modem_is_response_available_ok;
    serial_modem_send_fake.return_val = SERIAL_MODEM_TASK_STARTED;

    esp32_tick(&esp);
    TEST_ASSERT_EQUAL(ESP32_STATE_AT, esp.state);
    TEST_ASSERT_EQUAL(ESP32_AT_SENDING_BIN, esp.at_state);
}

void test_esp32_tick_stays_at_sending_bin_if_send_not_complete() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_WAITING_FOR_PROMPT;

    serial_modem_is_response_available_fake.custom_fake = serial_modem_is_response_available_ok;
    serial_modem_send_fake.return_val = SERIAL_MODEM_TASK_BUSY;

    esp32_tick(&esp);
    TEST_ASSERT_EQUAL(ESP32_STATE_AT, esp.state);
    TEST_ASSERT_EQUAL(ESP32_AT_WAITING_FOR_PROMPT, esp.at_state);
}

void test_esp32_tick_transitions_to_idle_if_sending_bin_timeout() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_SENDING_BIN;

    serial_modem_is_send_complete_fake.custom_fake = serial_modem_send_timeout;

    esp32_tick(&esp);
    TEST_ASSERT_EQUAL(ESP32_STATE_AT, esp.state);
    TEST_ASSERT_EQUAL(ESP32_AT_IDLE, esp.at_state);
}

void test_esp32_tick_transitions_to_receiving_bin_if_receive_response_started() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_SENDING_BIN;

    serial_modem_is_send_complete_fake.custom_fake = serial_modem_send_ok;
    serial_modem_receive_fake.return_val = SERIAL_MODEM_TASK_STARTED;

    esp32_tick(&esp);
    TEST_ASSERT_EQUAL(ESP32_STATE_AT, esp.state);
    TEST_ASSERT_EQUAL(ESP32_AT_RECEIVING_BIN_SEND_STATUS, esp.at_state);
}

void test_esp32_tick_transitions_to_error_state_if_failed_to_start_receiving_send_bin_response() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_SENDING_BIN;

    serial_modem_is_send_complete_fake.custom_fake = serial_modem_send_ok;
    serial_modem_receive_fake.return_val = SERIAL_MODEM_TASK_REJECTED;

    esp32_tick(&esp);
    TEST_ASSERT_EQUAL(ESP32_STATE_ERROR, esp.state);
    TEST_ASSERT_EQUAL(ESP32_AT_IDLE, esp.at_state);
}

void test_esp32_tick_stays_at_receiving_bin_send_status_if_response_not_yet_available() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_RECEIVING_BIN_SEND_STATUS;

    serial_modem_is_response_available_fake.return_val = false;

    esp32_tick(&esp);
    TEST_ASSERT_EQUAL(ESP32_STATE_AT, esp.state);
    TEST_ASSERT_EQUAL(ESP32_AT_RECEIVING_BIN_SEND_STATUS, esp.at_state);
}

void test_esp32_tick_transitions_to_error_state_if_to_send_bin_returned_error() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_RECEIVING_BIN_SEND_STATUS;

    serial_modem_is_response_available_fake.custom_fake = serial_modem_is_response_available_error;

    esp32_tick(&esp);
    TEST_ASSERT_EQUAL_UINT16(0, esp.response_length);
    TEST_ASSERT_EQUAL(ESP32_STATE_ERROR, esp.state);
    TEST_ASSERT_EQUAL(ESP32_AT_IDLE, esp.at_state);
}

void test_esp32_tick_stays_at_receiving_bin_send_status_if_receive_pending() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_RECEIVING_BIN_SEND_STATUS;

    serial_modem_is_response_available_fake.custom_fake = serial_modem_is_response_available_ok;
    serial_modem_receive_fake.return_val = SERIAL_MODEM_TASK_BUSY;

    esp32_tick(&esp);
    TEST_ASSERT_EQUAL(ESP32_STATE_AT, esp.state);
    TEST_ASSERT_EQUAL(ESP32_AT_RECEIVING_BIN_SEND_STATUS, esp.at_state);
}

void test_esp32_tick_transitions_to_error_status_if_receive_rejected() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_RECEIVING_BIN_SEND_STATUS;

    serial_modem_is_response_available_fake.custom_fake = serial_modem_is_response_available_ok;
    serial_modem_receive_fake.return_val = SERIAL_MODEM_TASK_REJECTED;

    esp32_tick(&esp);
    TEST_ASSERT_EQUAL_UINT16(0, esp.response_length);
    TEST_ASSERT_EQUAL(ESP32_STATE_ERROR, esp.state);
    TEST_ASSERT_EQUAL(ESP32_AT_IDLE, esp.at_state);
}

void test_esp32_tick_transitions_to_at_receiving_bin_if_receive_started() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_RECEIVING_BIN_SEND_STATUS;

    serial_modem_is_response_available_fake.custom_fake = serial_modem_is_response_available_ok;
    serial_modem_receive_fake.return_val = SERIAL_MODEM_TASK_STARTED;

    esp32_tick(&esp);
    TEST_ASSERT_EQUAL_UINT16(0, esp.response_length);
    TEST_ASSERT_EQUAL(ESP32_STATE_AT, esp.state);
    TEST_ASSERT_EQUAL(ESP32_AT_RECEIVING_BIN, esp.at_state);
}

void test_esp32_tick_stays_at_receiving_bin_if_response_not_yet_available() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_RECEIVING_BIN;

    serial_modem_is_response_available_fake.return_val = false;

    esp32_tick(&esp);
    TEST_ASSERT_EQUAL(ESP32_STATE_AT, esp.state);
    TEST_ASSERT_EQUAL(ESP32_AT_RECEIVING_BIN, esp.at_state);
}

static bool is_response_available_bin_payload(SerialModem *modem, uint16_t *response_length, SerialModemResponseStatus *status) {

    const char *ipd_response = "+IPD,8:cafebabe";

    if(response_length != NULL) {
        *response_length = strlen(ipd_response);
    }
    if(status != NULL) {
        *status = SERIAL_MODEM_RESPONSE_OK;
    }

    return true;
}

static bool is_response_available_error_payload(SerialModem *modem, uint16_t *respones_length, SerialModemResponseStatus *status) {

    const char *ipd_response = "ERROR\r\n";

    if(respones_length != NULL) {
        *respones_length = strlen(ipd_response);
    }
    if(status != NULL) {
        *status = SERIAL_MODEM_RESPONSE_ERROR;
    }

    return true;
}

void test_esp32_tick_transitions_to_at_response_ready() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_RECEIVING_BIN;

    serial_modem_is_response_available_fake.custom_fake = is_response_available_bin_payload;

    esp32_tick(&esp);
    TEST_ASSERT_EQUAL(ESP32_STATE_AT, esp.state);
    TEST_ASSERT_EQUAL(ESP32_AT_RESPONSE_READY, esp.at_state);
}

void test_esp32_tick_parses_ipd_message_if_response_ok() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_RECEIVING_BIN;
    memcpy(esp.response_buffer, "+IPD,8:cafebabe", 16);

    serial_modem_is_response_available_fake.custom_fake = is_response_available_bin_payload;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL_UINT16(8, esp.response_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY("cafebabe", esp.response_buffer, 8);
    TEST_ASSERT_EQUAL(ESP32_STATUS_OK, esp.response_status);
}

void test_esp32_tick_sets_response_if_response_other_than_ok() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_RECEIVING_BIN;
    memcpy(esp.response_buffer, "ERROR\r\n", 8);

    serial_modem_is_response_available_fake.custom_fake = is_response_available_error_payload;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL_UINT16(7, esp.response_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY("ERROR\r\n", esp.response_buffer, 7);
    TEST_ASSERT_EQUAL(ESP32_STATUS_ERROR, esp.response_status);
    TEST_ASSERT_EQUAL(ESP32_STATE_AT, esp.state);
    TEST_ASSERT_EQUAL(ESP32_AT_RESPONSE_READY, esp.at_state);
}

void test_esp32_tick_stays_at_response_ready() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_RESPONSE_READY;

    esp32_tick(&esp);
    TEST_ASSERT_EQUAL(ESP32_AT_RESPONSE_READY, esp.at_state);
}

void test_esp32_clear_at_response_resets_state(void) {
    esp32_init(&esp, &dummy_modem);
    
    // Arrange: Manually populate the response state
    esp.at_state = ESP32_AT_RESPONSE_READY;
    esp.response_length = 10;
    esp.response_status = ESP32_STATUS_OK;

    // Act
    esp32_clear_at_response(&esp);

    // Assert
    // Validates that clearing the response completely resets the AT state machine[cite: 7]
    TEST_ASSERT_EQUAL(0, esp.response_length);
    TEST_ASSERT_EQUAL(ESP32_STATUS_UNAVAILABLE, esp.response_status);
    TEST_ASSERT_EQUAL(ESP32_AT_IDLE, esp.at_state);
}

void test_esp32_clear_at_response_does_nothing_if_state_invalid() {
    esp32_init(&esp, &dummy_modem);

    esp.state = ESP32_STATE_ERROR;
    esp.at_state = ESP32_AT_IDLE;
    esp.response_length = 5;
    esp.response_status = ESP32_STATUS_OK;

    esp32_clear_at_response(&esp);

    TEST_ASSERT_EQUAL(ESP32_STATE_ERROR, esp.state);
    TEST_ASSERT_EQUAL(ESP32_AT_IDLE, esp.at_state);
    TEST_ASSERT_EQUAL_UINT16(5, esp.response_length);
    TEST_ASSERT_EQUAL(ESP32_STATUS_OK, esp.response_status);
}

void test_esp32_clear_at_response_does_nothing_if_response_not_available() {
    esp32_init(&esp, &dummy_modem);

    esp.state = ESP32_STATE_AT;
    esp.at_state = ESP32_AT_RECEIVING;
    esp.response_length = 5;
    esp.response_status = ESP32_STATUS_OK;

    esp32_clear_at_response(&esp);

    TEST_ASSERT_EQUAL(ESP32_STATE_AT, esp.state);
    TEST_ASSERT_EQUAL(ESP32_AT_RECEIVING, esp.at_state);
    TEST_ASSERT_EQUAL_UINT16(5, esp.response_length);
    TEST_ASSERT_EQUAL(ESP32_STATUS_OK, esp.response_status);
}

void test_esp32_status_str_return_correct_string() {
    TEST_ASSERT_EQUAL_STRING("ESP32_STATUS_OK", esp32_status_str(ESP32_STATUS_OK));
    TEST_ASSERT_EQUAL_STRING("ESP32_STATUS_ERROR", esp32_status_str(ESP32_STATUS_ERROR));
    TEST_ASSERT_EQUAL_STRING("ESP32_STATUS_TIMEOUT", esp32_status_str(ESP32_STATUS_TIMEOUT));
    TEST_ASSERT_EQUAL_STRING("ESP32_STATUS_OVERFLOW", esp32_status_str(ESP32_STATUS_OVERFLOW));
    TEST_ASSERT_EQUAL_STRING("ESP32_STATUS_PENDING", esp32_status_str(ESP32_STATUS_PENDING));
    TEST_ASSERT_EQUAL_STRING("ESP32_STATUS_UNAVAILABLE", esp32_status_str(ESP32_STATUS_UNAVAILABLE));
    TEST_ASSERT_EQUAL_STRING("ESP32_STATUS_INVALID_ARG", esp32_status_str(ESP32_STATUS_INVALID_ARG));
    TEST_ASSERT_EQUAL_STRING("ESP32_STATUS_INVALID_STATE", esp32_status_str(ESP32_STATUS_INVALID_STATE));
}

int main() {
    UNITY_BEGIN();

    RUN_TEST(test_esp32_init_validates_null_pointers);
    RUN_TEST(test_esp32_init_sets_initial_state);

    RUN_TEST(test_esp32_send_at_command_validates_input);
    RUN_TEST(test_esp32_send_at_command_success);
    RUN_TEST(test_esp32_send_at_command_returns_invalid_state);
    RUN_TEST(test_esp32_send_at_command_resets_response_data);
    RUN_TEST(test_esp32_send_at_command_returns_pending_when_modem_busy);

    RUN_TEST(test_esp32_send_binary_validates_input);
    RUN_TEST(test_esp32_send_binary_validates_state);
    RUN_TEST(test_esp32_send_binary_sets_bin_payload_if_send_scheduled);
    RUN_TEST(test_esp32_send_binary_returns_pending_if_modem_busy);
    RUN_TEST(test_esp32_send_binary_returns_invalid_arg_if_modem_rejected_send);

    RUN_TEST(test_esp32_tick_stays_at_sending_if_send_pending);
    RUN_TEST(test_esp32_tick_transitions_from_sending_to_receiving);
    RUN_TEST(test_esp32_tick_transitions_from_sending_to_idle);
    RUN_TEST(test_esp32_tick_transitions_from_receiving_to_ready);
    RUN_TEST(test_esp32_tick_stays_at_receiveing_if_response_not_available);

    RUN_TEST(test_esp32_tick_stays_at_init_bin_send_if_send_in_progress);
    RUN_TEST(test_esp32_tick_resets_to_at_idle_if_init_bin_send_timeout);
    RUN_TEST(test_esp32_tick_transitions_to_waiting_for_prompt_if_send_cip_command);
    RUN_TEST(test_esp32_tick_transitions_to_state_error_if_send_rejected);

    RUN_TEST(test_esp32_tick_stays_at_waiting_for_prompt_if_response_not_yet_available);
    RUN_TEST(test_esp32_tick_transitions_to_error_state_if_waiting_for_prompt_response_not_ok);
    RUN_TEST(test_esp32_tick_transitions_to_sending_bin_if_started_sending_bin_payload);

    RUN_TEST(test_esp32_tick_stays_at_sending_bin_if_send_not_complete);
    RUN_TEST(test_esp32_tick_transitions_to_idle_if_sending_bin_timeout);
    RUN_TEST(test_esp32_tick_transitions_to_receiving_bin_if_receive_response_started);
    RUN_TEST(test_esp32_tick_transitions_to_error_state_if_failed_to_start_receiving_send_bin_response);

    RUN_TEST(test_esp32_tick_stays_at_receiving_bin_send_status_if_response_not_yet_available);
    RUN_TEST(test_esp32_tick_transitions_to_error_state_if_to_send_bin_returned_error);
    RUN_TEST(test_esp32_tick_stays_at_receiving_bin_send_status_if_receive_pending);
    RUN_TEST(test_esp32_tick_transitions_to_error_status_if_receive_rejected);
    RUN_TEST(test_esp32_tick_transitions_to_at_receiving_bin_if_receive_started);

    RUN_TEST(test_esp32_tick_stays_at_receiving_bin_if_response_not_yet_available);
    RUN_TEST(test_esp32_tick_transitions_to_at_response_ready);
    RUN_TEST(test_esp32_tick_parses_ipd_message_if_response_ok);
    RUN_TEST(test_esp32_tick_sets_response_if_response_other_than_ok);

    RUN_TEST(test_esp32_tick_stays_at_response_ready);

    RUN_TEST(test_esp32_receive_at_response_validates_input);
    RUN_TEST(test_esp32_receive_at_response_validates_state);
    RUN_TEST(test_esp32_receive_at_response_returns_response_if_response_ready);
    RUN_TEST(test_esp32_receive_at_response_returns_status_pending);

    RUN_TEST(test_esp32_clear_at_response_resets_state);
    RUN_TEST(test_esp32_clear_at_response_does_nothing_if_state_invalid);
    RUN_TEST(test_esp32_clear_at_response_does_nothing_if_response_not_available);

    RUN_TEST(test_esp32_status_str_return_correct_string);

    return UNITY_END();
}
