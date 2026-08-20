#include "esp32_init.h"
#include "esp32.h"
#include "serial_modem.h"
#include "unity.h"
#include "fff.h"

DEFINE_FFF_GLOBALS

FAKE_VALUE_FUNC(bool, esp32_init, Esp32 *, SerialModem *);
FAKE_VOID_FUNC(esp32_tick, Esp32 *);

FAKE_VALUE_FUNC(Esp32Status, esp32_send_at_command, Esp32 *, uint8_t *, uint16_t);
FAKE_VALUE_FUNC(Esp32Status, esp32_send_binary, Esp32 *, uint8_t *, uint16_t);
FAKE_VALUE_FUNC(Esp32Status, esp32_receive_at_response, Esp32 *, uint8_t **, uint16_t *);

FAKE_VOID_FUNC(esp32_clear_at_response, Esp32 *);
FAKE_VALUE_FUNC(const char *, esp32_status_str, Esp32Status);

void setUp() {
    RESET_FAKE(esp32_init);
    RESET_FAKE(esp32_tick);
    RESET_FAKE(esp32_send_at_command);
    RESET_FAKE(esp32_send_binary);
    RESET_FAKE(esp32_receive_at_response);
    RESET_FAKE(esp32_clear_at_response);
    RESET_FAKE(esp32_status_str);
}

void tearDown() {
}

void GIVEN_ESP_CREATED_state_WHEN_tick_called_THEN_esp_starts_connecting_to_wifi() {
    esp32_send_at_command_fake.return_val = ESP32_STATUS_OK;

    Esp32 esp;
    EspInit init = (EspInit) {
        .esp = &esp,
        .host = "127.0.0.1",
        .port = "8080",
        .wifi_ssid = "ssid",
        .wifi_passwd = "passwd"
    };

    esp_init_tick(&init);

    TEST_ASSERT_EQUAL_UINT(1, esp32_send_at_command_fake.call_count);
    uint8_t expected_at_cmd[] = "AT+CWJAP=\"ssid\",\"passwd\"\r\n";
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_at_cmd, esp32_send_at_command_fake.arg1_val, sizeof(expected_at_cmd));
    TEST_ASSERT_EQUAL(ESP_WIFI_CONNECTING, init.state);
}

void GIVEN_ESP_CREATED_state_and_at_command_pending_WHEN_tick_called_THEN_esp_stays_at_ESP_CREATED_state() {
    esp32_send_at_command_fake.return_val = ESP32_STATUS_PENDING;

    Esp32 esp;
    EspInit init = (EspInit) {
        .esp = &esp,
        .host = "127.0.0.1",
        .port = "8080",
        .wifi_ssid = "ssid",
        .wifi_passwd = "passwd"
    };

    esp_init_tick(&init);

    TEST_ASSERT_EQUAL_UINT(1, esp32_send_at_command_fake.call_count);
    TEST_ASSERT_EQUAL(ESP_CREATED, init.state);
}

void GIVEN_ESP_CREATED_state_and_at_command_returned_error_WHEN_tick_called_THEN_state_set_to_ESP_INIT_ERROR() {
    esp32_send_at_command_fake.return_val = ESP32_STATUS_INVALID_ARG;

    Esp32 esp;
    EspInit init = (EspInit) {
        .esp = &esp,
        .host = "127.0.0.1",
        .port = "8080",
        .wifi_ssid = "ssid",
        .wifi_passwd = "passwd"
    };

    esp_init_tick(&init);

    TEST_ASSERT_EQUAL_UINT(1, esp32_send_at_command_fake.call_count);
    TEST_ASSERT_EQUAL(ESP_INIT_ERROR, init.state);
}

void GIVEN_esp_WHEN_tick_called_THEN_esp32_tick_called() {
    Esp32 esp;
    EspInit init = (EspInit) {
        .esp = &esp,
        .host = "127.0.0.1",
        .port = "8080",
        .wifi_ssid = "ssid",
        .wifi_passwd = "passwd"
    };

    esp_init_tick(&init);

    TEST_ASSERT_EQUAL(1, esp32_tick_fake.call_count);
}

void GIVEN_null_esp_WHEN_tick_called_THEN_nothing_happens() {
    EspInit init = (EspInit) {
        .esp = NULL,
        .host = "127.0.0.1",
        .port = "8080",
        .wifi_ssid = "ssid",
        .wifi_passwd = "passwd"
    };

    esp_init_tick(&init);

    TEST_ASSERT_EQUAL(0, esp32_tick_fake.call_count);
}

void GIVEN_null_init_struct_WHEN_tick_called_THEN_nothing_happend() {
    esp_init_tick(NULL);

    TEST_ASSERT_EQUAL(0, esp32_tick_fake.call_count);
}

void GIVEN_ESP_WIFI_CONNECTING_state_and_response_ok_WHEN_tick_called_THEN_transitions_to_ESP_TCP_CONNECT() {
    esp32_receive_at_response_fake.return_val = ESP32_STATUS_OK;

    Esp32 esp;
    EspInit init = (EspInit) {
        .esp = &esp,
        .host = "127.0.0.1",
        .port = "8080",
        .wifi_ssid = "ssid",
        .wifi_passwd = "passwd",

        .state = ESP_WIFI_CONNECTING
    };

    esp_init_tick(&init);

    TEST_ASSERT_EQUAL(1, esp32_receive_at_response_fake.call_count);
    TEST_ASSERT_EQUAL(ESP_TCP_CONNECT, init.state);
}

void GIVEN_ESP_WIFI_CONNECTING_state_and_response_pending_WHEN_tick_called_THEN_state_stays_the_same() {
    esp32_receive_at_response_fake.return_val = ESP32_STATUS_PENDING;

    Esp32 esp;
    EspInit init = (EspInit) {
        .esp = &esp,
        .host = "127.0.0.1",
        .port = "8080",
        .wifi_ssid = "ssid",
        .wifi_passwd = "passwd",

        .state = ESP_WIFI_CONNECTING
    };

    esp_init_tick(&init);

    TEST_ASSERT_EQUAL(1, esp32_receive_at_response_fake.call_count);
    TEST_ASSERT_EQUAL(ESP_WIFI_CONNECTING, init.state);
}

void GIVEN_ESP_WIFI_CONNECTING_state_and_response_error_WHEN_tick_called_THEN_state_becomes_ESP_INIT_ERROR() {
    esp32_receive_at_response_fake.return_val = ESP32_STATUS_ERROR;

    Esp32 esp;
    EspInit init = (EspInit) {
        .esp = &esp,
        .host = "127.0.0.1",
        .port = "8080",
        .wifi_ssid = "ssid",
        .wifi_passwd = "passwd",

        .state = ESP_WIFI_CONNECTING
    };

    esp_init_tick(&init);

    TEST_ASSERT_EQUAL(1, esp32_receive_at_response_fake.call_count);
    TEST_ASSERT_EQUAL(ESP_INIT_ERROR, init.state);
}

void GIVEN_ESP_TCP_CONNECT_state_WHEN_tick_called_THEN_transitions_to_ESP_TCP_CONNECTING() {
    esp32_send_at_command_fake.return_val = ESP32_STATUS_OK;

    Esp32 esp;
    EspInit init = (EspInit) {
        .esp = &esp,
        .host = "127.0.0.1",
        .port = "8080",
        .wifi_ssid = "ssid",
        .wifi_passwd = "passwd",

        .state = ESP_TCP_CONNECT
    };

    esp_init_tick(&init);

    TEST_ASSERT_EQUAL(1, esp32_send_at_command_fake.call_count);
    uint8_t expected_at_cmd[] = "AT+CIPSTART=\"TCP\",\"127.0.0.1\",8080\r\n";
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_at_cmd, esp32_send_at_command_fake.arg1_val, sizeof(expected_at_cmd));
    TEST_ASSERT_EQUAL(ESP_TCP_CONNECTING, init.state);
}

void GIVEN_ESP_TCP_CONNECT_state_and_send_at_pending_WHEN_tick_called_THEN_state_stays_the_same() {
    esp32_send_at_command_fake.return_val = ESP32_STATUS_PENDING;

    Esp32 esp;
    EspInit init = (EspInit) {
        .esp = &esp,
        .host = "127.0.0.1",
        .port = "8080",
        .wifi_ssid = "ssid",
        .wifi_passwd = "passwd",

        .state = ESP_TCP_CONNECT
    };

    esp_init_tick(&init);

    TEST_ASSERT_EQUAL(1, esp32_send_at_command_fake.call_count);
    TEST_ASSERT_EQUAL(ESP_TCP_CONNECT, init.state);
}

void GIVEN_ESP_TCP_CONNECT_state_and_send_at_error_WHEN_tick_called_THEN_state_transitions_to_ESP_INIT_ERROR() {
    esp32_send_at_command_fake.return_val = ESP32_STATUS_TIMEOUT;

    Esp32 esp;
    EspInit init = (EspInit) {
        .esp = &esp,
        .host = "127.0.0.1",
        .port = "8080",
        .wifi_ssid = "ssid",
        .wifi_passwd = "passwd",

        .state = ESP_TCP_CONNECT
    };

    esp_init_tick(&init);

    TEST_ASSERT_EQUAL(1, esp32_send_at_command_fake.call_count);
    TEST_ASSERT_EQUAL(ESP_INIT_ERROR, init.state);
}

void GIVEN_ESP_TCP_CONNECTING_state_WHEN_tick_called_THEN_state_transitions_to_ESP_INITIALIZED() {
    esp32_receive_at_response_fake.return_val = ESP32_STATUS_OK;

    Esp32 esp;
    EspInit init = (EspInit) {
        .esp = &esp,
        .host = "127.0.0.1",
        .port = "8080",
        .wifi_ssid = "ssid",
        .wifi_passwd = "passwd",

        .state = ESP_TCP_CONNECTING
    };

    esp_init_tick(&init);

    TEST_ASSERT_EQUAL(1, esp32_receive_at_response_fake.call_count);
    TEST_ASSERT_EQUAL(ESP_INITIALIZED, init.state);
}

void GIVEN_ESP_TCP_CONNECTING_state_and_receive_pending_WHEN_tick_called_THEN_state_stays_the_same() {
    esp32_receive_at_response_fake.return_val = ESP32_STATUS_PENDING;

    Esp32 esp;
    EspInit init = (EspInit) {
        .esp = &esp,
        .host = "127.0.0.1",
        .port = "8080",
        .wifi_ssid = "ssid",
        .wifi_passwd = "passwd",

        .state = ESP_TCP_CONNECTING
    };

    esp_init_tick(&init);

    TEST_ASSERT_EQUAL(1, esp32_receive_at_response_fake.call_count);
    TEST_ASSERT_EQUAL(ESP_TCP_CONNECTING, init.state);
}

void GIVEN_ESP_TCP_CONNECTING_state_and_receive_error_WHEN_tick_called_THEN_state_transitions_to_ESP_INIT_ERROR() {
    esp32_receive_at_response_fake.return_val = ESP32_STATUS_ERROR;

    Esp32 esp;
    EspInit init = (EspInit) {
        .esp = &esp,
        .host = "127.0.0.1",
        .port = "8080",
        .wifi_ssid = "ssid",
        .wifi_passwd = "passwd",

        .state = ESP_TCP_CONNECTING
    };

    esp_init_tick(&init);

    TEST_ASSERT_EQUAL(1, esp32_receive_at_response_fake.call_count);
    TEST_ASSERT_EQUAL(ESP_INIT_ERROR, init.state);
}

void GIVEN_ESP_INITIALIZED_state_WHEN_esp_is_initialized_called_THEN_true_returned() {
    Esp32 esp;
    EspInit init = (EspInit) {
        .esp = &esp,
        .host = "127.0.0.1",
        .port = "8080",
        .wifi_ssid = "ssid",
        .wifi_passwd = "passwd",

        .state = ESP_INITIALIZED
    };

    TEST_ASSERT_TRUE(esp_is_initialized(&init));
}

void GIVEN_ESP_ERROR_state_WHEN_esp_is_initialized_called_THEN_false_returned() {
    Esp32 esp;
    EspInit init = (EspInit) {
        .esp = &esp,
        .host = "127.0.0.1",
        .port = "8080",
        .wifi_ssid = "ssid",
        .wifi_passwd = "passwd",

        .state = ESP_INIT_ERROR
    };

    TEST_ASSERT_FALSE(esp_is_initialized(&init));
}

void GIVEN_ESP_INIT_ERROR_state_WHEN_esp_is_init_error_called_THEN_true_returned() {
    Esp32 esp;
    EspInit init = (EspInit) {
        .esp = &esp,
        .host = "127.0.0.1",
        .port = "8080",
        .wifi_ssid = "ssid",
        .wifi_passwd = "passwd",

        .state = ESP_INIT_ERROR
    };

    TEST_ASSERT_TRUE(esp_is_init_error(&init));
}

void GIVEN_ESP_INITIALIZED_state_WHEN_esp_is_init_error_called_THEN_false_returned() {
    Esp32 esp;
    EspInit init = (EspInit) {
        .esp = &esp,
        .host = "127.0.0.1",
        .port = "8080",
        .wifi_ssid = "ssid",
        .wifi_passwd = "passwd",

        .state = ESP_INITIALIZED
    };

    TEST_ASSERT_FALSE(esp_is_init_error(&init));
}

void GIVEN_null_init_struct_WHEN_esp_is_initialized_called_THEN_false_returned() {
    TEST_ASSERT_FALSE(esp_is_initialized(NULL));
}

void GIVEN_null_init_struct_WHEN_esp_is_init_error_called_THEN_false_returned() {
    TEST_ASSERT_FALSE(esp_is_init_error(NULL));
}

int main() {
    UNITY_BEGIN();

    RUN_TEST(GIVEN_ESP_CREATED_state_WHEN_tick_called_THEN_esp_starts_connecting_to_wifi);
    RUN_TEST(GIVEN_ESP_CREATED_state_and_at_command_pending_WHEN_tick_called_THEN_esp_stays_at_ESP_CREATED_state);
    RUN_TEST(GIVEN_ESP_CREATED_state_and_at_command_returned_error_WHEN_tick_called_THEN_state_set_to_ESP_INIT_ERROR);

    RUN_TEST(GIVEN_esp_WHEN_tick_called_THEN_esp32_tick_called);
    RUN_TEST(GIVEN_null_esp_WHEN_tick_called_THEN_nothing_happens);
    RUN_TEST(GIVEN_null_init_struct_WHEN_tick_called_THEN_nothing_happend);

    RUN_TEST(GIVEN_ESP_WIFI_CONNECTING_state_and_response_ok_WHEN_tick_called_THEN_transitions_to_ESP_TCP_CONNECT);
    RUN_TEST(GIVEN_ESP_WIFI_CONNECTING_state_and_response_pending_WHEN_tick_called_THEN_state_stays_the_same);
    RUN_TEST(GIVEN_ESP_WIFI_CONNECTING_state_and_response_pending_WHEN_tick_called_THEN_state_stays_the_same);

    RUN_TEST(GIVEN_ESP_TCP_CONNECT_state_WHEN_tick_called_THEN_transitions_to_ESP_TCP_CONNECTING);
    RUN_TEST(GIVEN_ESP_TCP_CONNECT_state_and_send_at_pending_WHEN_tick_called_THEN_state_stays_the_same);
    RUN_TEST(GIVEN_ESP_TCP_CONNECT_state_and_send_at_error_WHEN_tick_called_THEN_state_transitions_to_ESP_INIT_ERROR);

    RUN_TEST(GIVEN_ESP_TCP_CONNECTING_state_WHEN_tick_called_THEN_state_transitions_to_ESP_INITIALIZED);
    RUN_TEST(GIVEN_ESP_TCP_CONNECTING_state_and_receive_pending_WHEN_tick_called_THEN_state_stays_the_same);
    RUN_TEST(GIVEN_ESP_TCP_CONNECTING_state_and_receive_error_WHEN_tick_called_THEN_state_transitions_to_ESP_INIT_ERROR);

    RUN_TEST(GIVEN_ESP_INITIALIZED_state_WHEN_esp_is_initialized_called_THEN_true_returned);
    RUN_TEST(GIVEN_ESP_ERROR_state_WHEN_esp_is_initialized_called_THEN_false_returned);

    RUN_TEST(GIVEN_ESP_INIT_ERROR_state_WHEN_esp_is_init_error_called_THEN_true_returned);
    RUN_TEST(GIVEN_ESP_INITIALIZED_state_WHEN_esp_is_init_error_called_THEN_false_returned);

    RUN_TEST(GIVEN_null_init_struct_WHEN_esp_is_init_error_called_THEN_false_returned);
    RUN_TEST(GIVEN_null_init_struct_WHEN_esp_is_initialized_called_THEN_false_returned);

    return UNITY_END();
}
