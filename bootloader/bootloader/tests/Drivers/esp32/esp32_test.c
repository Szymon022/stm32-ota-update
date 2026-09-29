#include "esp32.h"
#include "serial_modem.h"
#include "unity.h"
#include "fff.h"
#include <stddef.h>
#include <string.h>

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


void GIVEN_NULL_pointers_WHEN_esp32_init_called_THEN_false_returned(void) {
    bool result = esp32_init(NULL, &dummy_modem);
    TEST_ASSERT_FALSE(result);

    result = esp32_init(&esp, NULL);
    TEST_ASSERT_FALSE(result);
}

void WHEN_esp32_init_called_THEN_valid_state_is_set(void) {
    bool result = esp32_init(&esp, &dummy_modem);
    
    TEST_ASSERT_TRUE(result);
    TEST_ASSERT_EQUAL_PTR(&dummy_modem, esp.modem);
    
    TEST_ASSERT_EQUAL(ESP32_STATE_AT, esp.state);
    TEST_ASSERT_EQUAL(ESP32_AT_IDLE, esp.at_state);
    TEST_ASSERT_EQUAL(0, esp.response_length);
    TEST_ASSERT_EQUAL(ESP32_RESPONSE_PENDING, esp.response_status);

    TEST_ASSERT_EQUAL_PTR(NULL, esp.bin_payload);
    TEST_ASSERT_EQUAL(0, esp.bin_payload_length);
}

void GIVEN_invalid_input_WHEN_esp32_send_at_command_called_THEN_ESP32_TASK_REJECTED_returned() {
    Esp32TaskStatus result = esp32_send_at_command(NULL, "AT\r\n", 4);

    TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, result);

    result = esp32_send_at_command(&esp, NULL, 15);
    TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, result);

    result = esp32_send_at_command(&esp, "AT\r\n", 0);
    TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, result);
}

void WHEN_esp32_send_at_command_called_THEN_ESP32_TASK_STARTED_returned_AND_transitioned_to_ESP32_AT_SENDING_state(void) {
    esp32_init(&esp, &dummy_modem);
    
    serial_modem_send_fake.return_val = SERIAL_MODEM_TASK_STARTED;

    Esp32TaskStatus status = esp32_send_at_command(&esp, dummy_command, sizeof(dummy_command));

    TEST_ASSERT_EQUAL(ESP32_TASK_STARTED, status);
    TEST_ASSERT_EQUAL(ESP32_AT_SENDING, esp.at_state);
    
    TEST_ASSERT_EQUAL(1, serial_modem_send_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(dummy_command, serial_modem_send_fake.arg1_val);
}

void GIVEN_esp_in_ESP32_STATE_ERROR_state_WHEN_esp32_send_at_command_called_THEN_ESP32_TASK_REJECTED_returned() {
    esp32_init(&esp, &dummy_modem);
    esp.state = ESP32_STATE_ERROR;

    Esp32TaskStatus status = esp32_send_at_command(&esp, "AT\r\n", 4);

    TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, status);
}

void WHEN_esp32_send_at_command_called_THEN_send_status_reset() {
    esp32_init(&esp, &dummy_modem);
    esp.send_status = ESP32_SEND_TIMEOUT;
    esp.response_status = ESP32_RESPONSE_OK;

    serial_modem_send_fake.return_val = SERIAL_MODEM_TASK_STARTED;

    esp32_send_at_command(&esp, dummy_command, sizeof(dummy_command));
    TEST_ASSERT_EQUAL(ESP32_SEND_PENDING, esp.send_status);
    TEST_ASSERT_EQUAL(ESP32_RESPONSE_OK, esp.response_status);
}

void GIVEN_serial_modem_busy_WHEN_esp32_send_at_command_called_THEN_ESP32_TASK_BUSY_returned_AND_send_not_started(void) {
    esp32_init(&esp, &dummy_modem);
    
    serial_modem_send_fake.return_val = SERIAL_MODEM_TASK_BUSY;

    Esp32TaskStatus status = esp32_send_at_command(&esp, dummy_command, sizeof(dummy_command));

    TEST_ASSERT_EQUAL(ESP32_TASK_BUSY, status);
    TEST_ASSERT_EQUAL(ESP32_AT_IDLE, esp.at_state);
}

void GIVEN_invalid_inputs_WHEN_esp32_send_binary_called_THEN_ESP32_TASK_REJECTED_returned() {
    esp32_init(&esp, &dummy_modem);

    Esp32TaskStatus status;
    uint8_t *payload = "cafebabe";

    status = esp32_send_binary(NULL, payload, 8);
    TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, status);

    status = esp32_send_binary(&esp, NULL, 8);
    TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, status);

    status = esp32_send_binary(&esp, payload, 0);
    TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, status);

    esp.modem = NULL;
    status = esp32_send_binary(&esp, payload, 8);
    TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, status);
}

void GIVEN_esp_in_ESP32_STATE_ERROR_state_WHEN_esp32_send_binary_called_THEN_ESP32_TASK_REJECTED_returned() {
    esp32_init(&esp, &dummy_modem);
    esp.state = ESP32_STATE_ERROR;

    Esp32TaskStatus status = esp32_send_binary(&esp, "cafebabe", 8);
    TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, status);
}

void WHEN_esp32_send_binary_called_THEN_payload_is_set() {
    esp32_init(&esp, &dummy_modem);

    uint8_t *payload = "cafebabe";
    serial_modem_send_fake.return_val = SERIAL_MODEM_TASK_STARTED;

    Esp32TaskStatus status = esp32_send_binary(&esp, payload, 8);
    TEST_ASSERT_EQUAL(ESP32_TASK_STARTED, status);

    TEST_ASSERT_EQUAL(ESP32_AT_INIT_BIN_SEND, esp.at_state);
    TEST_ASSERT_EQUAL_UINT8_ARRAY("cafebabe", esp.bin_payload, 8);
    TEST_ASSERT_EQUAL_UINT8_ARRAY("AT+CIPSEND=8\r\n", esp.cip_send_buffer, 14);
    TEST_ASSERT_EQUAL_UINT16(8, esp.bin_payload_length);
}

void GIVEN_serial_modem_busy_WHEN_esp32_send_binary_called_THEN_ESP32_TASK_BUSY_returned() {
    esp32_init(&esp, &dummy_modem);

    serial_modem_send_fake.return_val = SERIAL_MODEM_TASK_BUSY;
    uint8_t *payload = "cafebabe";

    Esp32TaskStatus status = esp32_send_binary(&esp, payload, 8);

    TEST_ASSERT_EQUAL(ESP32_TASK_BUSY, status);
}

void WHEN_esp32_send_binary_called_AND_serial_modem_rejected_task_THEN_ESP32_TASK_REJECTED_returned() {
    esp32_init(&esp, &dummy_modem);

    serial_modem_send_fake.return_val = SERIAL_MODEM_TASK_REJECTED;
    uint8_t *payload = "cafebabe";

    Esp32TaskStatus status = esp32_send_binary(&esp, payload, 8);

    TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, status);
}

void GIVEN_ESP32_AT_SENDING_state_WHEN_esp32_tick_called_AND_send_not_completed_THEN_no_transition_happen() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_SENDING;

    serial_modem_is_send_complete_fake.return_val = false;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(1, serial_modem_is_send_complete_fake.call_count);
    TEST_ASSERT_EQUAL(0, serial_modem_receive_fake.call_count);
    
    TEST_ASSERT_EQUAL(ESP32_AT_SENDING, esp.at_state);
}

void GIVEN_ESP32_AT_SENDING_state_WHEN_esp32_tick_called_AND_send_completed_THEN_transitions_to_ESP32_AT_IDLE(void) {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_SENDING;

    serial_modem_is_send_complete_fake.custom_fake = custom_is_send_complete_ok;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(1, serial_modem_tick_fake.call_count);
    TEST_ASSERT_EQUAL(1, serial_modem_is_send_complete_fake.call_count);
    
    TEST_ASSERT_EQUAL(ESP32_AT_IDLE, esp.at_state);
}

void GIVEN_ESP32_AT_RECEIVING_state_WHEN_esp32_tick_called_AND_response_ok_THEN_transitions_to_ESP32_RESPONSE_OK(void) {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_RECEIVING;

    serial_modem_is_response_available_fake.custom_fake = custom_is_response_available_ok;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(1, serial_modem_is_response_available_fake.call_count);
    
    TEST_ASSERT_EQUAL(ESP32_AT_IDLE, esp.at_state);
    TEST_ASSERT_EQUAL(4, esp.response_length);
    TEST_ASSERT_EQUAL(ESP32_RESPONSE_OK, esp.response_status);
}

void GIVEN_invalid_input_WHEN_esp32_receive_at_response_called_THEN_ESP32_TASK_REJECTED_returned() {
    esp32_init(&esp, &dummy_modem);

    Esp32TaskStatus status = esp32_receive_at_response(NULL);
    TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, status);

    esp.modem = NULL;
    status = esp32_receive_at_response(&esp);
    TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, status);
}

void GIVEN_ESP32_STATE_ERROR_state_WHEN_esp32_receive_at_response_called_THEN_ESP32_TASK_REJECTED_returned() {
    esp32_init(&esp, &dummy_modem);
    esp.state = ESP32_STATE_ERROR;

    Esp32TaskStatus status = esp32_receive_at_response(&esp);

    TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, status);
}

void WHEN_esp32_receive_at_response_called_AND_serial_modem_receive_started_THEN_ESP32_TASK_STARTED_returned() {
    esp32_init(&esp, &dummy_modem);
    serial_modem_receive_fake.return_val = SERIAL_MODEM_TASK_STARTED;

    Esp32TaskStatus status = esp32_receive_at_response(&esp);

    TEST_ASSERT_EQUAL(ESP32_TASK_STARTED, status);
    TEST_ASSERT_EQUAL(ESP32_AT_RECEIVING, esp.at_state);
    TEST_ASSERT_EQUAL(ESP32_RESPONSE_PENDING, esp.response_status);
    TEST_ASSERT_EQUAL_INT16(0, esp.response_length);
}

void WHEN_esp32_receive_at_response_AND_serial_modem_busy_THEN_returns_ESP32_TASK_BUSY() {
    esp32_init(&esp, &dummy_modem);
    serial_modem_receive_fake.return_val = SERIAL_MODEM_TASK_BUSY;

    Esp32TaskStatus status = esp32_receive_at_response(&esp);

    TEST_ASSERT_EQUAL(ESP32_TASK_BUSY, status);
}

void WHEN_esp32_receive_at_response_AND_serial_modem_task_rejected_THEN_returns_ESP32_TASK_REJECTED() {
    esp32_init(&esp, &dummy_modem);
    serial_modem_receive_fake.return_val = SERIAL_MODEM_TASK_REJECTED;

    Esp32TaskStatus status = esp32_receive_at_response(&esp);

    TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, status);
}

void WHEN_esp32_receive_at_response_called_AND_esp_not_in_ESP32_AT_IDLE_state_THEN_ESP32_TASK_BUSY_returned() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_SENDING;
    serial_modem_receive_fake.return_val = SERIAL_MODEM_TASK_STARTED;

    Esp32TaskStatus status = esp32_receive_at_response(&esp);

    TEST_ASSERT_EQUAL(ESP32_TASK_BUSY, status);
}

void GIVEN_ESP32_AT_RECEIVING_state_WHEN_esp32_tick_called_AND_response_not_available_THEN_no_state_transition() {
    esp32_init(&esp, &dummy_modem);

    esp.at_state = ESP32_AT_RECEIVING;
    serial_modem_is_response_available_fake.return_val = false;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL(1, serial_modem_is_response_available_fake.call_count);
    TEST_ASSERT_EQUAL(ESP32_AT_RECEIVING, esp.at_state);
}

void GIVEN_ESP32_AT_INIT_BIN_SEND_state_WHEN_esp32_tick_called_AND_send_in_progress_THEN_no_state_transition() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_INIT_BIN_SEND;

    serial_modem_is_send_complete_fake.return_val = false;

    esp32_tick(&esp);
    TEST_ASSERT_EQUAL(ESP32_AT_INIT_BIN_SEND, esp.at_state);
}

static bool serial_modem_send_timeout(const SerialModem *modem, SerialModemSendStatus *status) {
    if(status != NULL) {
        *status = SERIAL_MODEM_SEND_TIMEOUT;
    }
    return true;
}

static bool serial_modem_send_ok(const SerialModem *modem, SerialModemSendStatus *status) {
    if(status != NULL) {
        *status = SERIAL_MODEM_SEND_OK;
    }
    return true;
}

void GIVEN_ESP32_AT_INIT_BIN_SEND_state_WHEN_esp32_tick_called_AND_send_timeout_THEN_transitions_to_ESP32_AT_IDLE() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_INIT_BIN_SEND;

    serial_modem_is_send_complete_fake.custom_fake = serial_modem_send_timeout;

    esp32_tick(&esp);
    TEST_ASSERT_EQUAL(ESP32_AT_IDLE, esp.at_state);
}

void GIVEN_ESP32_AT_INIT_BIN_SEND_state_WHEN_esp32_tick_called_AND_send_completed_THEN_transitions_to_ESP32_AT_WAITING_FOR_PROMPT() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_INIT_BIN_SEND;

    serial_modem_is_send_complete_fake.custom_fake = serial_modem_send_ok;
    serial_modem_receive_fake.return_val = SERIAL_MODEM_TASK_STARTED;

    esp32_tick(&esp);
    TEST_ASSERT_EQUAL(ESP32_AT_WAITING_FOR_PROMPT, esp.at_state);
}

void GIVEN_ESP32_AT_INIT_BIN_SEND_state_WHEN_esp32_tick_AND_receive_rejected_THEN_transitions_to_ESP32_AT_IDLE_state() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_INIT_BIN_SEND;

    serial_modem_is_send_complete_fake.custom_fake = serial_modem_send_ok;
    serial_modem_receive_fake.return_val = SERIAL_MODEM_TASK_REJECTED;

    esp32_tick(&esp);
    TEST_ASSERT_EQUAL(ESP32_AT_IDLE, esp.at_state);
    TEST_ASSERT_EQUAL(ESP32_STATE_AT, esp.state);
}

void GIVEN_ESP32_AT_WAITING_FOR_PROMPT_state_WHEN_esp32_tick_called_AND_response_not_available_THEN_no_transition_happens() {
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

void GIVEN_ESP32_AT_WAITING_FOR_PROMPT_state_WHEN_esp32_tick_called_AND_serial_modem_returned_error_response_THEN_transitions_to_ESP32_AT_IDLE() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_WAITING_FOR_PROMPT;

    serial_modem_is_response_available_fake.custom_fake = serial_modem_is_response_available_error;

    esp32_tick(&esp);
    TEST_ASSERT_EQUAL_UINT16(0, esp.response_length);
    TEST_ASSERT_EQUAL(ESP32_STATE_AT, esp.state);
    TEST_ASSERT_EQUAL(ESP32_AT_IDLE, esp.at_state);
}

void GIVEN_ESP32_AT_WAITING_FOR_PROMPT_state_WHEN_esp32_tick_called_AND_send_started_THEN_transitions_to_ESP32_AT_SENDING_BIN() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_WAITING_FOR_PROMPT;

    serial_modem_is_response_available_fake.custom_fake = serial_modem_is_response_available_ok;
    serial_modem_send_fake.return_val = SERIAL_MODEM_TASK_STARTED;

    esp32_tick(&esp);
    TEST_ASSERT_EQUAL(ESP32_STATE_AT, esp.state);
    TEST_ASSERT_EQUAL(ESP32_AT_SENDING_BIN, esp.at_state);
}

void GIVEN_ESP32_AT_WAITING_FOR_PROMPT_state_WHEN_esp32_tick_called_AND_send_not_started_THEN_no_transtion_happens() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_WAITING_FOR_PROMPT;

    serial_modem_is_response_available_fake.custom_fake = serial_modem_is_response_available_ok;
    serial_modem_send_fake.return_val = SERIAL_MODEM_TASK_BUSY;

    esp32_tick(&esp);
    TEST_ASSERT_EQUAL(ESP32_STATE_AT, esp.state);
    TEST_ASSERT_EQUAL(ESP32_AT_WAITING_FOR_PROMPT, esp.at_state);
}

void GIVEN_ESP32_AT_SENDING_BIN_state_WHEN_esp32_tick_called_AND_send_timeout_THEN_transitions_to_ESP32_AT_IDLE() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_SENDING_BIN;

    serial_modem_is_send_complete_fake.custom_fake = serial_modem_send_timeout;

    esp32_tick(&esp);
    TEST_ASSERT_EQUAL(ESP32_STATE_AT, esp.state);
    TEST_ASSERT_EQUAL(ESP32_AT_IDLE, esp.at_state);
}

void GIVEN_ESP32_AT_SENDING_BIN_state_WHEN_esp32_tick_called_AND_send_started_THEN_transitions_to_ESP32_AT_RECEIVING_BIN_SEND_STATUS() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_SENDING_BIN;

    serial_modem_is_send_complete_fake.custom_fake = serial_modem_send_ok;
    serial_modem_receive_fake.return_val = SERIAL_MODEM_TASK_STARTED;

    esp32_tick(&esp);
    TEST_ASSERT_EQUAL(ESP32_STATE_AT, esp.state);
    TEST_ASSERT_EQUAL(ESP32_AT_RECEIVING_BIN_SEND_STATUS, esp.at_state);
}

void GIVEN_ESP32_AT_SENDING_BIN_state_WHEN_esp32_tick_called_AND_serial_receive_rejected_THEN_transitions_to_ESP32_AT_IDLE() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_SENDING_BIN;

    serial_modem_is_send_complete_fake.custom_fake = serial_modem_send_ok;
    serial_modem_receive_fake.return_val = SERIAL_MODEM_TASK_REJECTED;

    esp32_tick(&esp);
    TEST_ASSERT_EQUAL(ESP32_STATE_AT, esp.state);
    TEST_ASSERT_EQUAL(ESP32_AT_IDLE, esp.at_state);
}

void GIVEN_ESP32_AT_RECEIVING_BIN_SEND_STATUS_state_WHEN_esp32_tick_called_AND_no_response_THEN_no_transtions_happens() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_RECEIVING_BIN_SEND_STATUS;

    serial_modem_is_response_available_fake.return_val = false;

    esp32_tick(&esp);
    TEST_ASSERT_EQUAL(ESP32_STATE_AT, esp.state);
    TEST_ASSERT_EQUAL(ESP32_AT_RECEIVING_BIN_SEND_STATUS, esp.at_state);
}

void GIVEN_ESP32_AT_RECEIVING_BIN_SEND_STATUS_state_WHEN_esp32_tick_called_AND_response_error_THEN_transitions_to_ESP32_AT_IDLE() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_RECEIVING_BIN_SEND_STATUS;

    serial_modem_is_response_available_fake.custom_fake = serial_modem_is_response_available_error;

    esp32_tick(&esp);
    TEST_ASSERT_EQUAL_UINT16(0, esp.response_length);
    TEST_ASSERT_EQUAL(ESP32_STATE_AT, esp.state);
    TEST_ASSERT_EQUAL(ESP32_AT_IDLE, esp.at_state);
}

void GIVEN_ESP32_AT_RECEIVING_BIN_SEND_STATUS_state_WHEN_esp32_tick_called_AND_response_ok_THEN_transitions_to_ESP32_STATE_IDLE() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_RECEIVING_BIN_SEND_STATUS;

    serial_modem_is_response_available_fake.custom_fake = serial_modem_is_response_available_ok;

    esp32_tick(&esp);
    TEST_ASSERT_EQUAL_UINT16(0, esp.response_length);
    TEST_ASSERT_EQUAL(ESP32_STATE_AT, esp.state);
    TEST_ASSERT_EQUAL(ESP32_AT_IDLE, esp.at_state);
}

void GIVEN_ESP32_AT_RECEIVING_BIN_state_WHEN_esp32_tick_called_AND_repsonse_not_available_THEN_no_transtions_happens() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_RECEIVING_BIN;

    serial_modem_is_response_available_fake.return_val = false;

    esp32_tick(&esp);
    TEST_ASSERT_EQUAL(ESP32_STATE_AT, esp.state);
    TEST_ASSERT_EQUAL(ESP32_AT_RECEIVING_BIN, esp.at_state);
}

static bool is_response_available_bin_payload(const SerialModem *modem, uint16_t *response_length, SerialModemResponseStatus *status) {

    const char *ipd_response = "+IPD,8:cafebabe";

    if(response_length != NULL) {
        *response_length = strlen(ipd_response);
    }
    if(status != NULL) {
        *status = SERIAL_MODEM_RESPONSE_OK;
    }

    return true;
}

static bool is_response_available_error_payload(const SerialModem *modem, uint16_t *respones_length, SerialModemResponseStatus *status) {

    const char *ipd_response = "ERROR\r\n";

    if(respones_length != NULL) {
        *respones_length = strlen(ipd_response);
    }
    if(status != NULL) {
        *status = SERIAL_MODEM_RESPONSE_ERROR;
    }

    return true;
}

void GIVEN_ESP32_AT_RECEIVING_BIN_state_WHEN_esp32_tick_called_AND_response_ok_THEN_transitions_to_ESP32_AT_IDLE() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_RECEIVING_BIN;
    const char ipd_response[] = "+IPD,8:cafebabe";
    memcpy(&esp.response_buffer, ipd_response, sizeof(ipd_response));

    serial_modem_is_response_available_fake.custom_fake = is_response_available_bin_payload;

    esp32_tick(&esp);
    TEST_ASSERT_EQUAL(ESP32_STATE_AT, esp.state);
    TEST_ASSERT_EQUAL(ESP32_AT_IDLE, esp.at_state);
}

void GIVEN_ESP32_AT_RECEIVING_BIN_state_WHEN_esp32_tick_called_AND_response_ok_THEN_response_is_parsed() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_RECEIVING_BIN;
    memcpy(esp.response_buffer, "+IPD,8:cafebabe", 16);

    serial_modem_is_response_available_fake.custom_fake = is_response_available_bin_payload;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL_UINT16(8, esp.response_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY("cafebabe", esp.response_buffer, 8);
    TEST_ASSERT_EQUAL(ESP32_RESPONSE_OK, esp.response_status);

    TEST_ASSERT_EQUAL(ESP32_AT_IDLE, esp.at_state);
}

void GIVEN_ESP32_AT_RECEIVING_BIN_state_WHEN_esp32_tick_called_AND_response_error_THEN_response_is_parsed() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_RECEIVING_BIN;
    memcpy(esp.response_buffer, "ERROR\r\n", 8);

    serial_modem_is_response_available_fake.custom_fake = is_response_available_error_payload;

    esp32_tick(&esp);

    TEST_ASSERT_EQUAL_UINT16(7, esp.response_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY("ERROR\r\n", esp.response_buffer, 7);
    TEST_ASSERT_EQUAL(ESP32_RESPONSE_ERROR, esp.response_status);
    TEST_ASSERT_EQUAL(ESP32_STATE_AT, esp.state);
    TEST_ASSERT_EQUAL(ESP32_AT_IDLE, esp.at_state);
}

void GIVEN_invalid_input_WHEN_esp32_receive_bin_response_called_THEN_ESP32_TASK_REJECTED_returned() {
    TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, esp32_receive_bin_response(NULL));

    esp.modem = NULL;
    TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, esp32_receive_bin_response(&esp));
}

void GIVEN_ESP32_STATE_ERROR_state_WHEN_esp32_receive_bin_response_called_THEN_ESP32_TASK_REJECTED_returned() {
    esp.state = ESP32_STATE_ERROR;

    TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, esp32_receive_bin_response(&esp));
}

void WHEN_esp32_receive_bin_response_called_AND_serial_modem_receive_started_THEN_ESP32_TASK_STARTED_returned_AND_response_info_reset() {
    esp32_init(&esp, &dummy_modem);

    esp.response_length = 16;
    esp.response_status = ESP32_RESPONSE_OVERFLOW;

    serial_modem_receive_fake.return_val = SERIAL_MODEM_TASK_STARTED;

    Esp32TaskStatus status = esp32_receive_bin_response(&esp);

    TEST_ASSERT_EQUAL(ESP32_TASK_STARTED, status);
    TEST_ASSERT_EQUAL_UINT16(0, esp.response_length);
    TEST_ASSERT_EQUAL(ESP32_RESPONSE_PENDING, esp.response_status);
}

void WHEN_esp32_receive_bin_response_called_AND_serial_modem_receive_busy_THEN_ESP32_TASK_BUSY_returned() {
    esp32_init(&esp, &dummy_modem);

    serial_modem_receive_fake.return_val = SERIAL_MODEM_TASK_BUSY;

    Esp32TaskStatus status = esp32_receive_bin_response(&esp);

    TEST_ASSERT_EQUAL(ESP32_TASK_BUSY, status);
}

void WHEN_esp32_receive_bin_response_called_AND_serial_modem_rejected_THEN_ESP32_TASK_REJECTED_returned() {
    esp32_init(&esp, &dummy_modem);

    serial_modem_receive_fake.return_val = SERIAL_MODEM_TASK_REJECTED;

    Esp32TaskStatus status = esp32_receive_bin_response(&esp);

    TEST_ASSERT_EQUAL(ESP32_TASK_REJECTED, status);
}

void WHEN_esp32_receive_bin_response_called_AND_esp_no_in_ESP32_AT_IDLE_state_THEN_ESP32_TASK_BUSY_returned() {
    esp32_init(&esp, &dummy_modem);
    esp.at_state = ESP32_AT_RECEIVING;

    serial_modem_receive_fake.return_val = SERIAL_MODEM_TASK_STARTED;

    Esp32TaskStatus status = esp32_receive_bin_response(&esp);

    TEST_ASSERT_EQUAL(ESP32_TASK_BUSY, status);
}

void GIVEN_invalid_args_WHEN_esp32_is_send_complete_called_THEN_false_returned() {
    TEST_ASSERT_FALSE(esp32_is_send_complete(NULL, NULL));

    esp32_init(&esp, &dummy_modem);
    esp.state = ESP32_STATE_AT;
    esp.at_state = ESP32_AT_SENDING;
    TEST_ASSERT_FALSE(esp32_is_send_complete(&esp, NULL));

    esp32_init(&esp, &dummy_modem);
    esp.state = ESP32_STATE_ERROR;
    esp.at_state = ESP32_AT_IDLE;
    TEST_ASSERT_FALSE(esp32_is_send_complete(&esp, NULL));
}

void GIVEN_ESP32_AT_STATE_state_AND_ESP32_AT_IDLE_state_WHEN_esp32_is_send_complete_called_THEN_true_returned_AND_send_status() {
    esp32_init(&esp, &dummy_modem);
    esp.send_status = ESP32_SEND_TIMEOUT;

    Esp32SendStatus status;
    TEST_ASSERT_TRUE(esp32_is_send_complete(&esp, &status));
    TEST_ASSERT_EQUAL(ESP32_SEND_TIMEOUT, status);

    TEST_ASSERT_TRUE(esp32_is_send_complete(&esp, NULL));
}

void GIVEN_invalid_args_WHEN_esp32_is_response_ready_called_THEN_false_returned() {
    TEST_ASSERT_FALSE(esp32_is_response_ready(NULL, NULL));

    esp32_init(&esp, &dummy_modem);
    esp.state = ESP32_STATE_AT;
    esp.at_state = ESP32_AT_SENDING;
    TEST_ASSERT_FALSE(esp32_is_response_ready(&esp, NULL));

    esp32_init(&esp, &dummy_modem);
    esp.state = ESP32_STATE_ERROR;
    esp.at_state = ESP32_AT_IDLE;
    TEST_ASSERT_FALSE(esp32_is_response_ready(&esp, NULL));
}

void GIVEN_ESP32_AT_STATE_state_AND_ESP32_AT_IDLE_state_WHEN_esp32_is_response_ready_called_THEN_true_returned_AND_send_status() {
    esp32_init(&esp, &dummy_modem);
    esp.response_status = ESP32_RESPONSE_TIMEOUT;

    Esp32ResponseStatus status;
    TEST_ASSERT_TRUE(esp32_is_response_ready(&esp, &status));
    TEST_ASSERT_EQUAL(ESP32_RESPONSE_TIMEOUT, status);

    TEST_ASSERT_TRUE(esp32_is_response_ready(&esp, NULL));
}

void GIVEN_invalid_args_WHEN_esp32_get_response_called_THEN_false_returned() {
    TEST_ASSERT_FALSE(esp32_get_response(NULL, NULL, 10, NULL));

    esp32_init(&esp, &dummy_modem);
    esp.state = ESP32_STATE_AT;
    esp.at_state = ESP32_AT_SENDING;
    TEST_ASSERT_FALSE(esp32_get_response(&esp, NULL, 10, NULL));

    esp32_init(&esp, &dummy_modem);
    esp.state = ESP32_STATE_ERROR;
    esp.at_state = ESP32_AT_IDLE;
    TEST_ASSERT_FALSE(esp32_get_response(&esp, NULL, 10, NULL));

    esp32_init(&esp, &dummy_modem);
    esp.state = ESP32_STATE_AT;
    esp.at_state = ESP32_AT_IDLE;
    TEST_ASSERT_FALSE(esp32_get_response(&esp, NULL, 0, NULL));
}

void GIVEN_ESP32_AT_STATE_state_AND_ESP32_AT_IDLE_state_WHEN_esp32_get_response_called_THEN_true_returned_AND_response_and_response_length_returned() {
    esp32_init(&esp, &dummy_modem);
    esp.state = ESP32_STATE_AT;
    esp.at_state = ESP32_AT_IDLE;


    char response[] = "cafebabe";
    size_t response_length = strlen(response);
    esp.response_length = response_length;
    memcpy(esp.response_buffer, response, response_length);

    uint8_t actual_response[1024];
    uint16_t actual_length;
    TEST_ASSERT_TRUE(esp32_get_response(&esp, actual_response, 1024, &actual_length));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(response, actual_response, response_length);
    TEST_ASSERT_EQUAL_UINT16(response_length, actual_length);
}

int main() {
    UNITY_BEGIN();

    RUN_TEST(GIVEN_NULL_pointers_WHEN_esp32_init_called_THEN_false_returned);
    RUN_TEST(WHEN_esp32_init_called_THEN_valid_state_is_set);

    RUN_TEST(WHEN_esp32_send_at_command_called_THEN_ESP32_TASK_STARTED_returned_AND_transitioned_to_ESP32_AT_SENDING_state);
    RUN_TEST(WHEN_esp32_send_at_command_called_THEN_send_status_reset);
    RUN_TEST(GIVEN_invalid_input_WHEN_esp32_send_at_command_called_THEN_ESP32_TASK_REJECTED_returned);
    RUN_TEST(GIVEN_serial_modem_busy_WHEN_esp32_send_at_command_called_THEN_ESP32_TASK_BUSY_returned_AND_send_not_started);
    RUN_TEST(GIVEN_esp_in_ESP32_STATE_ERROR_state_WHEN_esp32_send_at_command_called_THEN_ESP32_TASK_REJECTED_returned);

    RUN_TEST(WHEN_esp32_send_binary_called_AND_serial_modem_rejected_task_THEN_ESP32_TASK_REJECTED_returned);
    RUN_TEST(WHEN_esp32_send_binary_called_THEN_payload_is_set);
    RUN_TEST(GIVEN_invalid_inputs_WHEN_esp32_send_binary_called_THEN_ESP32_TASK_REJECTED_returned);
    RUN_TEST(GIVEN_serial_modem_busy_WHEN_esp32_send_binary_called_THEN_ESP32_TASK_BUSY_returned);
    RUN_TEST(GIVEN_esp_in_ESP32_STATE_ERROR_state_WHEN_esp32_send_binary_called_THEN_ESP32_TASK_REJECTED_returned);

    RUN_TEST(GIVEN_ESP32_AT_SENDING_state_WHEN_esp32_tick_called_AND_send_not_completed_THEN_no_transition_happen);
    RUN_TEST(GIVEN_ESP32_AT_SENDING_state_WHEN_esp32_tick_called_AND_send_completed_THEN_transitions_to_ESP32_AT_IDLE);
    RUN_TEST(GIVEN_ESP32_AT_RECEIVING_state_WHEN_esp32_tick_called_AND_response_ok_THEN_transitions_to_ESP32_RESPONSE_OK);
    RUN_TEST(GIVEN_ESP32_AT_RECEIVING_state_WHEN_esp32_tick_called_AND_response_not_available_THEN_no_state_transition);

    RUN_TEST(GIVEN_ESP32_AT_INIT_BIN_SEND_state_WHEN_esp32_tick_called_AND_send_in_progress_THEN_no_state_transition);
    RUN_TEST(GIVEN_ESP32_AT_INIT_BIN_SEND_state_WHEN_esp32_tick_called_AND_send_timeout_THEN_transitions_to_ESP32_AT_IDLE);
    RUN_TEST(GIVEN_ESP32_AT_INIT_BIN_SEND_state_WHEN_esp32_tick_called_AND_send_completed_THEN_transitions_to_ESP32_AT_WAITING_FOR_PROMPT);
    RUN_TEST(GIVEN_ESP32_AT_INIT_BIN_SEND_state_WHEN_esp32_tick_AND_receive_rejected_THEN_transitions_to_ESP32_AT_IDLE_state);

    RUN_TEST(GIVEN_ESP32_AT_WAITING_FOR_PROMPT_state_WHEN_esp32_tick_called_AND_response_not_available_THEN_no_transition_happens);
    RUN_TEST(GIVEN_ESP32_AT_WAITING_FOR_PROMPT_state_WHEN_esp32_tick_called_AND_serial_modem_returned_error_response_THEN_transitions_to_ESP32_AT_IDLE);
    RUN_TEST(GIVEN_ESP32_AT_WAITING_FOR_PROMPT_state_WHEN_esp32_tick_called_AND_send_started_THEN_transitions_to_ESP32_AT_SENDING_BIN);

    RUN_TEST(GIVEN_ESP32_AT_WAITING_FOR_PROMPT_state_WHEN_esp32_tick_called_AND_send_not_started_THEN_no_transtion_happens);
    RUN_TEST(GIVEN_ESP32_AT_SENDING_BIN_state_WHEN_esp32_tick_called_AND_send_timeout_THEN_transitions_to_ESP32_AT_IDLE);
    RUN_TEST(GIVEN_ESP32_AT_SENDING_BIN_state_WHEN_esp32_tick_called_AND_send_started_THEN_transitions_to_ESP32_AT_RECEIVING_BIN_SEND_STATUS);
    RUN_TEST(GIVEN_ESP32_AT_SENDING_BIN_state_WHEN_esp32_tick_called_AND_serial_receive_rejected_THEN_transitions_to_ESP32_AT_IDLE);

    RUN_TEST(GIVEN_ESP32_AT_RECEIVING_BIN_SEND_STATUS_state_WHEN_esp32_tick_called_AND_no_response_THEN_no_transtions_happens);
    RUN_TEST(GIVEN_ESP32_AT_RECEIVING_BIN_SEND_STATUS_state_WHEN_esp32_tick_called_AND_response_error_THEN_transitions_to_ESP32_AT_IDLE);
    RUN_TEST(GIVEN_ESP32_AT_RECEIVING_BIN_SEND_STATUS_state_WHEN_esp32_tick_called_AND_response_ok_THEN_transitions_to_ESP32_STATE_IDLE);
    RUN_TEST(GIVEN_ESP32_AT_RECEIVING_BIN_SEND_STATUS_state_WHEN_esp32_tick_called_AND_response_ok_THEN_transitions_to_ESP32_STATE_IDLE);

    RUN_TEST(GIVEN_ESP32_AT_RECEIVING_BIN_state_WHEN_esp32_tick_called_AND_repsonse_not_available_THEN_no_transtions_happens);
    RUN_TEST(GIVEN_ESP32_AT_RECEIVING_BIN_state_WHEN_esp32_tick_called_AND_response_ok_THEN_transitions_to_ESP32_AT_IDLE);
    RUN_TEST(GIVEN_ESP32_AT_RECEIVING_BIN_state_WHEN_esp32_tick_called_AND_response_ok_THEN_response_is_parsed);
    RUN_TEST(GIVEN_ESP32_AT_RECEIVING_BIN_state_WHEN_esp32_tick_called_AND_response_error_THEN_response_is_parsed);

    RUN_TEST(GIVEN_invalid_input_WHEN_esp32_receive_at_response_called_THEN_ESP32_TASK_REJECTED_returned);
    RUN_TEST(GIVEN_ESP32_STATE_ERROR_state_WHEN_esp32_receive_at_response_called_THEN_ESP32_TASK_REJECTED_returned);
    RUN_TEST(WHEN_esp32_receive_at_response_called_AND_serial_modem_receive_started_THEN_ESP32_TASK_STARTED_returned);
    RUN_TEST(WHEN_esp32_receive_at_response_AND_serial_modem_busy_THEN_returns_ESP32_TASK_BUSY);
    RUN_TEST(WHEN_esp32_receive_at_response_AND_serial_modem_task_rejected_THEN_returns_ESP32_TASK_REJECTED);
    RUN_TEST(WHEN_esp32_receive_at_response_called_AND_esp_not_in_ESP32_AT_IDLE_state_THEN_ESP32_TASK_BUSY_returned);

    RUN_TEST(GIVEN_invalid_input_WHEN_esp32_receive_bin_response_called_THEN_ESP32_TASK_REJECTED_returned);
    RUN_TEST(GIVEN_ESP32_STATE_ERROR_state_WHEN_esp32_receive_bin_response_called_THEN_ESP32_TASK_REJECTED_returned);
    RUN_TEST(WHEN_esp32_receive_bin_response_called_AND_serial_modem_receive_started_THEN_ESP32_TASK_STARTED_returned_AND_response_info_reset);
    RUN_TEST(WHEN_esp32_receive_bin_response_called_AND_serial_modem_receive_busy_THEN_ESP32_TASK_BUSY_returned);
    RUN_TEST(WHEN_esp32_receive_bin_response_called_AND_serial_modem_rejected_THEN_ESP32_TASK_REJECTED_returned);
    RUN_TEST(WHEN_esp32_receive_bin_response_called_AND_esp_no_in_ESP32_AT_IDLE_state_THEN_ESP32_TASK_BUSY_returned);

    RUN_TEST(GIVEN_invalid_args_WHEN_esp32_is_send_complete_called_THEN_false_returned);
    RUN_TEST(GIVEN_ESP32_AT_STATE_state_AND_ESP32_AT_IDLE_state_WHEN_esp32_is_send_complete_called_THEN_true_returned_AND_send_status);
    RUN_TEST(GIVEN_invalid_args_WHEN_esp32_is_response_ready_called_THEN_false_returned);
    RUN_TEST(GIVEN_ESP32_AT_STATE_state_AND_ESP32_AT_IDLE_state_WHEN_esp32_is_response_ready_called_THEN_true_returned_AND_send_status);

    RUN_TEST(GIVEN_invalid_args_WHEN_esp32_get_response_called_THEN_false_returned);
    RUN_TEST(GIVEN_ESP32_AT_STATE_state_AND_ESP32_AT_IDLE_state_WHEN_esp32_get_response_called_THEN_true_returned_AND_response_and_response_length_returned);

    return UNITY_END();
}
