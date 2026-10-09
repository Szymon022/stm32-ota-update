#include "esp32_init.h"
#include "esp32.h"
#include "unity.h"
#include "fff.h"
#include <stdio.h>

DEFINE_FFF_GLOBALS

FAKE_VALUE_FUNC(Esp32TaskStatus, esp32_send_at_command_async, Esp32 *, uint8_t *, uint16_t, Esp32AtCallback, uint32_t);
FAKE_VOID_FUNC(esp32_tick, Esp32 *);

static EspInit esp_init;
static Esp32 dummy_esp32;

void setUp(void)
{
    memset(&esp_init, 0, sizeof(EspInit));
    memset(&dummy_esp32, 0, sizeof(Esp32));

    esp32_send_at_command_async_fake.return_val = ESP32_TASK_STARTED;
}

void tearDown(void)
{
    RESET_FAKE(esp32_send_at_command_async);
    RESET_FAKE(esp32_tick);
}

void GIVEN_NULL_pointers_WHEN_espinit_called_THEN_returns_false_AND_no_state_changed(void)
{
    char ssid[] = "TestSSID";
    char pass[] = "TestPass";

    TEST_ASSERT_FALSE(espinit(NULL, &dummy_esp32, ssid, pass));

    TEST_ASSERT_FALSE(espinit(&esp_init, NULL, ssid, pass));

    TEST_ASSERT_NULL(esp_init.esp);
    TEST_ASSERT_NULL(esp_init.wifi_ssid);
    TEST_ASSERT_NULL(esp_init.wifi_passwd);
}

void GIVEN_valid_arguments_WHEN_espinit_called_THEN_returns_true_AND_fields_are_initialized(void)
{
    char ssid[] = "MyWiFi";
    char pass[] = "Secret123";

    bool result = espinit(&esp_init, &dummy_esp32, ssid, pass);

    TEST_ASSERT_TRUE(result);
    TEST_ASSERT_EQUAL(ESP_INIT_DISABLING_ECHO, esp_init.state);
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
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123");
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
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123");
    esp_init.state = ESP_INIT_DISABLING_ECHO;
    esp32_send_at_command_async_fake.return_val = ESP32_TASK_REJECTED;

    espinit_tick(&esp_init);

    TEST_ASSERT_EQUAL(ESP_INIT_ERROR, esp_init.state);
    TEST_ASSERT_EQUAL(1, esp32_send_at_command_async_fake.call_count);
    TEST_ASSERT_EQUAL(1, esp32_tick_fake.call_count);
}

void GIVEN_ESP_INIT_DISABLING_ECHO_state_WHEN_espinit_tick_called_AND_task_busy_THEN_state_stays_the_same(void)
{
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123");
    esp_init.state = ESP_INIT_DISABLING_ECHO;
    esp32_send_at_command_async_fake.return_val = ESP32_TASK_BUSY;

    espinit_tick(&esp_init);

    TEST_ASSERT_EQUAL(ESP_INIT_DISABLING_ECHO, esp_init.state);
    TEST_ASSERT_EQUAL(1, esp32_send_at_command_async_fake.call_count);
    TEST_ASSERT_EQUAL(1, esp32_tick_fake.call_count);
}

void GIVEN_ESP_INIT_WAIT_DISABLING_ECHO_state_WHEN_callback_invoked_with_OK_THEN_transitions_to_ENABLING_STATION_MODE(void)
{
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123");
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
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123");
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
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123");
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
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123");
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
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123");
    esp_init.state = ESP_INIT_ENABLING_STATION_MODE;
    esp32_send_at_command_async_fake.return_val = ESP32_TASK_REJECTED;

    espinit_tick(&esp_init);

    TEST_ASSERT_EQUAL(ESP_INIT_ERROR, esp_init.state);
    TEST_ASSERT_EQUAL(1, esp32_send_at_command_async_fake.call_count);
    TEST_ASSERT_EQUAL(1, esp32_tick_fake.call_count);
}

void GIVEN_ESP_INIT_ENABLING_STATION_MODE_state_WHEN_espinit_tick_called_AND_task_busy_THEN_state_stays_the_same(void)
{
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123");
    esp_init.state = ESP_INIT_ENABLING_STATION_MODE;
    esp32_send_at_command_async_fake.return_val = ESP32_TASK_BUSY;

    espinit_tick(&esp_init);

    TEST_ASSERT_EQUAL(ESP_INIT_ENABLING_STATION_MODE, esp_init.state);
    TEST_ASSERT_EQUAL(1, esp32_send_at_command_async_fake.call_count);
    TEST_ASSERT_EQUAL(1, esp32_tick_fake.call_count);
}

void GIVEN_ESP_INIT_WAIT_ENABLING_STATION_MODE_state_WHEN_callback_invoked_with_OK_THEN_transitions_to_CONNECTING_WIFI(void)
{
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123");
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
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123");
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
    espinit(&esp_init, &dummy_esp32, "MySSID", "Pass123");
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
    espinit(&esp_init, &dummy_esp32, "HomeNet", "SuperSecretKey");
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
    espinit(&esp_init, &dummy_esp32, "HomeNet", "SuperSecretKey");
    esp_init.state = ESP_INIT_CONNECTING_WIFI;
    esp32_send_at_command_async_fake.return_val = ESP32_TASK_REJECTED;

    espinit_tick(&esp_init);

    TEST_ASSERT_EQUAL(ESP_INIT_ERROR, esp_init.state);
    TEST_ASSERT_EQUAL(1, esp32_send_at_command_async_fake.call_count);
    TEST_ASSERT_EQUAL(1, esp32_tick_fake.call_count);
}

void GIVEN_ESP_INIT_CONNECTING_WIFI_state_WHEN_espinit_tick_called_AND_task_busy_THEN_state_stays_the_same(void)
{
    espinit(&esp_init, &dummy_esp32, "HomeNet", "SuperSecretKey");
    esp_init.state = ESP_INIT_CONNECTING_WIFI;
    esp32_send_at_command_async_fake.return_val = ESP32_TASK_BUSY;

    espinit_tick(&esp_init);

    TEST_ASSERT_EQUAL(ESP_INIT_CONNECTING_WIFI, esp_init.state);
    TEST_ASSERT_EQUAL(1, esp32_send_at_command_async_fake.call_count);
    TEST_ASSERT_EQUAL(1, esp32_tick_fake.call_count);
}

void GIVEN_ESP_INIT_WAIT_CONNECTING_WIFI_state_WHEN_callback_invoked_with_OK_THEN_transitions_to_ESP_INIT_DONE(void)
{
    espinit(&esp_init, &dummy_esp32, "HomeNet", "SuperSecretKey");
    esp_init.state = ESP_INIT_CONNECTING_WIFI;
    esp32_send_at_command_async_fake.return_val = ESP32_TASK_STARTED;

    espinit_tick(&esp_init);
    TEST_ASSERT_EQUAL(ESP_INIT_WAIT_CONNECTING_WIFI, esp_init.state);

    // Retrieve and invoke captured on_wifi_connect callback
    Esp32AtCallback cb = esp32_send_at_command_async_fake.arg3_val;
    TEST_ASSERT_NOT_NULL(cb);

    cb(ESP32_OK, NULL, 0, dummy_esp32.context);

    TEST_ASSERT_EQUAL(ESP_INIT_DONE, esp_init.state);
}

void GIVEN_ESP_INIT_WAIT_CONNECTING_WIFI_state_WHEN_callback_invoked_with_error_THEN_transitions_to_ESP_INIT_ERROR(void)
{
    espinit(&esp_init, &dummy_esp32, "HomeNet", "SuperSecretKey");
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
    espinit(&esp_init, &dummy_esp32, "HomeNet", "SuperSecretKey");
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
    printf("\n");

    printf("[espinit_tick()]--------------------\n");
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
    RUN_TEST(GIVEN_ESP_INIT_WAIT_CONNECTING_WIFI_state_WHEN_callback_invoked_with_OK_THEN_transitions_to_ESP_INIT_DONE);
    RUN_TEST(GIVEN_ESP_INIT_WAIT_CONNECTING_WIFI_state_WHEN_callback_invoked_with_error_THEN_transitions_to_ESP_INIT_ERROR);
    RUN_TEST(GIVEN_ESP_INIT_WAIT_CONNECTING_WIFI_state_WHEN_callback_invoked_with_NULL_context_THEN_nothing_happens);
    printf("\n");

    return UNITY_END();
}
