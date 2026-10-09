#include "esp32.h"
#include "packet_defs.h"
#include "socket_client.h"
#include "unity.h"
#include "fff.h"
#include "unity_internals.h"

DEFINE_FFF_GLOBALS;

FAKE_VALUE_FUNC(uint32_t, HAL_GetTick);
FAKE_VOID_FUNC(esp32_tick, Esp32 *);
FAKE_VALUE_FUNC(Esp32TaskStatus, esp32_send_at_command_async, Esp32 *, uint8_t *, uint16_t, Esp32AtCallback, uint32_t);
FAKE_VALUE_FUNC(Esp32TaskStatus, esp32_send_binary_async, Esp32 *, uint8_t *, uint16_t, Esp32AtCallback, uint32_t);

FAKE_VALUE_FUNC(bool, framer_init, Framer *);
FAKE_VALUE_FUNC(bool, framer_feed_bytes, Framer *, uint8_t *, uint16_t);
FAKE_VALUE_FUNC(bool, framer_get_packet, Framer *, Packet *);
FAKE_VALUE_FUNC(bool, framer_consume_packet, Framer *);

FAKE_VALUE_FUNC(bool, packet_create_status, Packet *, PacketType, uint8_t);
FAKE_VALUE_FUNC(bool, packet_create_data, Packet *, const uint8_t *, uint16_t, uint8_t);
FAKE_VALUE_FUNC(bool, packet_to_bytes, const Packet *, uint8_t *, uint16_t, uint16_t *);
FAKE_VALUE_FUNC(bool, packet_verify_crc, const Packet *);

FAKE_VOID_FUNC(spy_connection_callback, bool, void *);
FAKE_VOID_FUNC(spy_send_callback, SocketStatus, void *);
FAKE_VOID_FUNC(spy_data_callback, SocketStatus, uint8_t *, uint16_t, void *);

static SocketClient client;
static Esp32 dummy_esp32;

void setUp(void)
{
    memset(&client, 0, sizeof(SocketClient));
    memset(&dummy_esp32, 0, sizeof(Esp32));

    RESET_FAKE(HAL_GetTick);
    RESET_FAKE(esp32_tick);
    RESET_FAKE(esp32_send_at_command_async);
    RESET_FAKE(esp32_send_binary_async);
    RESET_FAKE(framer_init);
    RESET_FAKE(framer_feed_bytes);
    RESET_FAKE(framer_get_packet);
    RESET_FAKE(framer_consume_packet);
    RESET_FAKE(packet_create_status);
    RESET_FAKE(packet_create_data);
    RESET_FAKE(packet_to_bytes);
    RESET_FAKE(packet_verify_crc);
    RESET_FAKE(spy_connection_callback);
    RESET_FAKE(spy_send_callback);
    RESET_FAKE(spy_data_callback);

    framer_init_fake.return_val = true;
    framer_feed_bytes_fake.return_val = true;
    framer_consume_packet_fake.return_val = true;
    packet_create_status_fake.return_val = true;
    packet_create_data_fake.return_val = true;
    packet_to_bytes_fake.return_val = true;
    packet_verify_crc_fake.return_val = true;
    esp32_send_at_command_async_fake.return_val = ESP32_TASK_STARTED;
    esp32_send_binary_async_fake.return_val = ESP32_TASK_STARTED;
    HAL_GetTick_fake.return_val = 1000;
}

void tearDown(void)
{
}

void GIVEN_NULL_ptrs_WHEN_socket_init_called_THEN_false_returned(void)
{
    bool res1 = socket_init(NULL, &dummy_esp32, spy_connection_callback, spy_data_callback, (void *)0x1234);
    TEST_ASSERT_FALSE(res1);

    bool res2 = socket_init(&client, NULL, spy_connection_callback, spy_data_callback, (void *)0x1234);
    TEST_ASSERT_FALSE(res2);

    TEST_ASSERT_EQUAL(0, framer_init_fake.call_count);
}

void GIVEN_framer_init_fails_WHEN_socket_init_called_THEN_false_returned(void)
{
    framer_init_fake.return_val = false;

    bool res = socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, (void *)0x1234);

    TEST_ASSERT_FALSE(res);
    TEST_ASSERT_EQUAL(1, framer_init_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(&client.framer, framer_init_fake.arg0_val);
}

void WHEN_socket_init_called_THEN_true_returned_AND_fields_set_correctly(void)
{
    void *test_context = (void *)0xBEEF;

    bool res = socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, test_context);

    TEST_ASSERT_TRUE(res);

    // Verify Framer initialization
    TEST_ASSERT_EQUAL(1, framer_init_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(&client.framer, framer_init_fake.arg0_val);

    // Verify Esp32 bindings and internal callback hooks
    TEST_ASSERT_EQUAL_PTR(&dummy_esp32, client.esp32);
    TEST_ASSERT_NOT_NULL(dummy_esp32.ipd_callback);
    TEST_ASSERT_NOT_NULL(dummy_esp32.network_callback);
    TEST_ASSERT_EQUAL_PTR(&client, dummy_esp32.context);

    // Verify Client callbacks and context
    TEST_ASSERT_EQUAL_PTR(test_context, client.context);
    TEST_ASSERT_EQUAL_PTR(spy_connection_callback, client.connection_callback);
    TEST_ASSERT_EQUAL_PTR(spy_data_callback, client.data_callback);
    TEST_ASSERT_NULL(client.send_callback);

    // Verify Sequence counters and state resets
    TEST_ASSERT_EQUAL(0, client.sequence_number);
    TEST_ASSERT_EQUAL(-1, client.last_received_sequence_number);
    TEST_ASSERT_EQUAL(-1, client.last_send_sequence_number);
    TEST_ASSERT_EQUAL(0, client.send_length);
    TEST_ASSERT_EQUAL(0, client.status_length);
    TEST_ASSERT_EQUAL(0, client.resend_counter);

    // Verify initial states
    TEST_ASSERT_EQUAL(SOCKET_DISCONNECTED, client.connection_state);
    TEST_ASSERT_EQUAL(SOCKET_IDLE, client.state);
}

void GIVEN_NULL_ptrs_WHEN_socket_connect_called_THEN_SOCKET_TASK_REJECTED_returned(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, NULL);

    TEST_ASSERT_EQUAL(SOCKET_TASK_REJECTED, socket_connect(NULL, "192.168.1.1", "8080"));
    TEST_ASSERT_EQUAL(SOCKET_TASK_REJECTED, socket_connect(&client, NULL, "8080"));
    TEST_ASSERT_EQUAL(SOCKET_TASK_REJECTED, socket_connect(&client, "192.168.1.1", NULL));

    TEST_ASSERT_EQUAL(0, esp32_send_at_command_async_fake.call_count);
}

void GIVEN_client_in_invalid_state_WHEN_socket_connect_called_THEN_SOCKET_TASK_REJECTED_returned(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, NULL);

    // Any state other than SOCKET_IDLE must reject
    client.state = SOCKET_SENDING;

    SocketTaskStatus res = socket_connect(&client, "192.168.1.10", "5000");

    TEST_ASSERT_EQUAL(SOCKET_TASK_REJECTED, res);
    TEST_ASSERT_EQUAL(SOCKET_DISCONNECTED, client.connection_state);
    TEST_ASSERT_EQUAL(0, esp32_send_at_command_async_fake.call_count);
}

void GIVEN_client_already_connected_WHEN_socket_connect_called_THEN_SOCKET_TASK_REJECTED_returned(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, NULL);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_IDLE;

    SocketTaskStatus res = socket_connect(&client, "10.0.0.1", "1234");

    TEST_ASSERT_EQUAL(SOCKET_TASK_REJECTED, res);
    TEST_ASSERT_EQUAL(SOCKET_CONNECTED, client.connection_state);
    TEST_ASSERT_EQUAL(0, esp32_send_at_command_async_fake.call_count);
}

void WHEN_socket_connect_called_THEN_send_command_set_properly(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, NULL);
    esp32_send_at_command_async_fake.return_val = ESP32_TASK_STARTED;

    const char ip[] = "192.168.1.50";
    const char port[] = "9000";
    char expected_cmd[] = "AT+CIPSTART=\"TCP\",\"192.168.1.50\",9000\r\n";
    uint16_t expected_len = strlen(expected_cmd);

    socket_connect(&client, ip, port);

    TEST_ASSERT_EQUAL(1, esp32_send_at_command_async_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(&dummy_esp32, esp32_send_at_command_async_fake.arg0_val);
    TEST_ASSERT_EQUAL_PTR(client.send_buffer, esp32_send_at_command_async_fake.arg1_val);
    TEST_ASSERT_EQUAL_STRING_LEN(expected_cmd, (char *)esp32_send_at_command_async_fake.arg1_val, expected_len);
    TEST_ASSERT_EQUAL(expected_len, esp32_send_at_command_async_fake.arg2_val);
    TEST_ASSERT_EQUAL(expected_len, client.send_length);
    TEST_ASSERT_NOT_NULL(esp32_send_at_command_async_fake.arg3_val);
    TEST_ASSERT_EQUAL(5000, esp32_send_at_command_async_fake.arg4_val);
}

void WHEN_socket_connect_called_AND_scheduled_command_send_THEN_SOCKET_TASK_STARTED_returned_AND_connection_state_set_to_SOCKET_CONNECTING_SEND(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, NULL);
    esp32_send_at_command_async_fake.return_val = ESP32_TASK_STARTED;

    SocketTaskStatus res = socket_connect(&client, "192.168.1.1", "80");

    TEST_ASSERT_EQUAL(SOCKET_TASK_STARTED, res);
    TEST_ASSERT_EQUAL(SOCKET_CONNECTING, client.connection_state);
}

void WHEN_socket_connect_called_AND_esp_busy_THEN_SOCKET_TASK_BUSY_returned_AND_connection_state_stays_the_same(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, NULL);
    esp32_send_at_command_async_fake.return_val = ESP32_TASK_BUSY;

    SocketTaskStatus res = socket_connect(&client, "192.168.1.1", "80");

    TEST_ASSERT_EQUAL(SOCKET_TASK_BUSY, res);
    TEST_ASSERT_EQUAL(SOCKET_DISCONNECTED, client.connection_state);
}

void WHEN_socket_connect_called_AND_esp_rejected_send_THEN_SOCKET_TASK_REJECTED_returned_AND_connection_state_stays_the_same(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, NULL);
    esp32_send_at_command_async_fake.return_val = ESP32_TASK_REJECTED;

    SocketTaskStatus res = socket_connect(&client, "192.168.1.1", "80");

    TEST_ASSERT_EQUAL(SOCKET_TASK_REJECTED, res);
    TEST_ASSERT_EQUAL(SOCKET_DISCONNECTED, client.connection_state);
}

void GIVEN_SOCKET_CONNECTING_state_WHEN_on_connect_response_receives_OK_THEN_transitions_to_CONNECTED_AND_connection_callback_fired(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, (void *)0x1234);
    socket_connect(&client, "192.168.1.1", "80");

    // Extract captured AT callback from esp32_send_at_command_async
    Esp32AtCallback cb = esp32_send_at_command_async_fake.arg3_val;
    TEST_ASSERT_NOT_NULL(cb);

    cb(ESP32_OK, NULL, 0, &client);

    TEST_ASSERT_EQUAL(SOCKET_CONNECTED, client.connection_state);
    TEST_ASSERT_EQUAL(1, spy_connection_callback_fake.call_count);
    TEST_ASSERT_TRUE(spy_connection_callback_fake.arg0_val);
    TEST_ASSERT_EQUAL_PTR((void *)0x1234, spy_connection_callback_fake.arg1_val);
}

void GIVEN_SOCKET_CONNECTING_state_WHEN_on_connect_response_receives_error_THEN_transitions_to_DISCONNECTED_AND_connection_callback_fired(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, (void *)0x1234);
    socket_connect(&client, "192.168.1.1", "80");

    Esp32AtCallback cb = esp32_send_at_command_async_fake.arg3_val;
    TEST_ASSERT_NOT_NULL(cb);

    cb(ESP32_ERROR, NULL, 0, &client);

    TEST_ASSERT_EQUAL(SOCKET_DISCONNECTED, client.connection_state);
    TEST_ASSERT_EQUAL(1, spy_connection_callback_fake.call_count);
    TEST_ASSERT_FALSE(spy_connection_callback_fake.arg0_val);
    TEST_ASSERT_EQUAL_PTR((void *)0x1234, spy_connection_callback_fake.arg1_val);
}

void GIVEN_dummy_esp32_WHEN_network_event_TCP_CONNECTED_received_THEN_transitions_to_CONNECTED_AND_callback_fired(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, (void *)0x5678);

    // Call internal network_callback hooked to esp32
    dummy_esp32.network_callback(ESP32_TCP_CONNECTED, dummy_esp32.context);

    TEST_ASSERT_EQUAL(SOCKET_CONNECTED, client.connection_state);
    TEST_ASSERT_EQUAL(1, spy_connection_callback_fake.call_count);
    TEST_ASSERT_TRUE(spy_connection_callback_fake.arg0_val);
    TEST_ASSERT_EQUAL_PTR((void *)0x5678, spy_connection_callback_fake.arg1_val);
}

void GIVEN_CONNECTED_state_WHEN_network_event_TCP_DISCONNECTED_received_THEN_transitions_to_DISCONNECTED_AND_callback_fired(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, (void *)0x5678);
    client.connection_state = SOCKET_CONNECTED;

    dummy_esp32.network_callback(ESP32_TCP_DISCONNECTED, dummy_esp32.context);

    TEST_ASSERT_EQUAL(SOCKET_DISCONNECTED, client.connection_state);
    TEST_ASSERT_EQUAL(1, spy_connection_callback_fake.call_count);
    TEST_ASSERT_FALSE(spy_connection_callback_fake.arg0_val);
    TEST_ASSERT_EQUAL_PTR((void *)0x5678, spy_connection_callback_fake.arg1_val);
}

void GIVEN_client_sending_WHEN_disconnected_THEN_send_callback_aborted_with_ERROR_AND_state_reset_to_IDLE(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, (void *)0x9999);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_SENDING;
    client.send_callback = spy_send_callback;

    dummy_esp32.network_callback(ESP32_WIFI_DISCONNECTED, dummy_esp32.context);

    TEST_ASSERT_EQUAL(SOCKET_DISCONNECTED, client.connection_state);
    TEST_ASSERT_EQUAL(SOCKET_IDLE, client.state);
    TEST_ASSERT_NULL(client.send_callback);

    // Verify send_callback was aborted with ERROR
    TEST_ASSERT_EQUAL(1, spy_send_callback_fake.call_count);
    TEST_ASSERT_EQUAL(SOCKET_STATUS_ERROR, spy_send_callback_fake.arg0_val);
    TEST_ASSERT_EQUAL_PTR((void *)0x9999, spy_send_callback_fake.arg1_val);

    // Verify connection_callback was informed
    TEST_ASSERT_EQUAL(1, spy_connection_callback_fake.call_count);
    TEST_ASSERT_FALSE(spy_connection_callback_fake.arg0_val);
}

void GIVEN_SOCKET_DISCONNECTING_state_WHEN_on_disconnect_response_invoked_with_error_THEN_still_transitions_to_DISCONNECTED(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, (void *)0x4321);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_IDLE;
    esp32_send_at_command_async_fake.return_val = ESP32_TASK_STARTED;

    socket_disconnect(&client);

    Esp32AtCallback cb = esp32_send_at_command_async_fake.arg3_val;
    TEST_ASSERT_NOT_NULL(cb);

    // Call with ESP32_ERROR (e.g. socket was already closed on server side)
    cb(ESP32_ERROR, NULL, 0, &client);

    TEST_ASSERT_EQUAL(SOCKET_DISCONNECTED, client.connection_state);
    TEST_ASSERT_EQUAL(1, spy_connection_callback_fake.call_count);
    TEST_ASSERT_FALSE(spy_connection_callback_fake.arg0_val);
}

void GIVEN_socket_is_connected_called_WHEN_various_states_provided_THEN_expected_boolean_returned(void)
{
    // 1. NULL pointer guard
    TEST_ASSERT_FALSE(socket_is_connected(NULL));

    // 2. Disconnected state
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, NULL);
    client.connection_state = SOCKET_DISCONNECTED;
    TEST_ASSERT_FALSE(socket_is_connected(&client));

    // 3. Connecting state
    client.connection_state = SOCKET_CONNECTING;
    TEST_ASSERT_FALSE(socket_is_connected(&client));

    // 4. Disconnecting state
    client.connection_state = SOCKET_DISCONNECTING;
    TEST_ASSERT_FALSE(socket_is_connected(&client));

    // 5. Connected state
    client.connection_state = SOCKET_CONNECTED;
    TEST_ASSERT_TRUE(socket_is_connected(&client));
}

void GIVEN_NULL_ptr_WHEN_socket_disconnect_called_THEN_SOCKET_TASK_REJECTED_returned(void)
{
    TEST_ASSERT_EQUAL(SOCKET_TASK_REJECTED, socket_disconnect(NULL));
    TEST_ASSERT_EQUAL(0, esp32_send_at_command_async_fake.call_count);
}

void GIVEN_client_in_invalid_state_WHEN_socket_disconnect_called_THEN_SOCKET_TASK_REJECTED_returned(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, NULL);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_SENDING;

    SocketTaskStatus res = socket_disconnect(&client);

    TEST_ASSERT_EQUAL(SOCKET_TASK_REJECTED, res);
    TEST_ASSERT_EQUAL(SOCKET_CONNECTED, client.connection_state);
    TEST_ASSERT_EQUAL(0, esp32_send_at_command_async_fake.call_count);
}

void GIVEN_client_already_disconnected_WHEN_socket_disconnect_called_THEN_SOCKET_TASK_REJECTED_returned(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, NULL);
    client.connection_state = SOCKET_DISCONNECTED;
    client.state = SOCKET_IDLE;

    SocketTaskStatus res = socket_disconnect(&client);

    TEST_ASSERT_EQUAL(SOCKET_TASK_REJECTED, res);
    TEST_ASSERT_EQUAL(SOCKET_DISCONNECTED, client.connection_state);
    TEST_ASSERT_EQUAL(0, esp32_send_at_command_async_fake.call_count);
}

void GIVEN_SOCKET_CONNECTED_state_WHEN_socket_disconnect_called_AND_scheduled_command_send_THEN_SOCKET_TASK_STARTED_returned_AND_connection_state_set_to_SOCKET_DISCONNECTING_SEND(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, NULL);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_IDLE;
    esp32_send_at_command_async_fake.return_val = ESP32_TASK_STARTED;

    char expected_cmd[] = "AT+CIPCLOSE=0\r\n";
    uint16_t expected_len = sizeof(expected_cmd);

    SocketTaskStatus res = socket_disconnect(&client);

    TEST_ASSERT_EQUAL(SOCKET_TASK_STARTED, res);
    TEST_ASSERT_EQUAL(SOCKET_DISCONNECTING, client.connection_state);

    TEST_ASSERT_EQUAL(1, esp32_send_at_command_async_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(&dummy_esp32, esp32_send_at_command_async_fake.arg0_val);
    TEST_ASSERT_EQUAL_STRING_LEN(expected_cmd, (char *)esp32_send_at_command_async_fake.arg1_val, expected_len);
    TEST_ASSERT_EQUAL(expected_len, esp32_send_at_command_async_fake.arg2_val);
    TEST_ASSERT_NOT_NULL(esp32_send_at_command_async_fake.arg3_val);
    TEST_ASSERT_EQUAL(5000, esp32_send_at_command_async_fake.arg4_val);
}

void WHEN_socket_disconnect_called_AND_esp_busy_THEN_SOCKET_TASK_BUSY_returned_AND_connection_state_stays_the_same(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, NULL);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_IDLE;
    esp32_send_at_command_async_fake.return_val = ESP32_TASK_BUSY;

    SocketTaskStatus res = socket_disconnect(&client);

    TEST_ASSERT_EQUAL(SOCKET_TASK_BUSY, res);
    TEST_ASSERT_EQUAL(SOCKET_CONNECTED, client.connection_state);
}

void WHEN_socket_disconnect_called_AND_esp_rejected_send_THEN_SOCKET_TASK_REJECTED_returned_AND_connection_state_stays_the_same(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, NULL);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_IDLE;
    esp32_send_at_command_async_fake.return_val = ESP32_TASK_REJECTED;

    SocketTaskStatus res = socket_disconnect(&client);

    TEST_ASSERT_EQUAL(SOCKET_TASK_REJECTED, res);
    TEST_ASSERT_EQUAL(SOCKET_CONNECTED, client.connection_state);
}

void GIVEN_SOCKET_DISCONNECTING_state_WHEN_on_disconnect_response_invoked_THEN_transitions_to_DISCONNECTED_AND_connection_callback_fired(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, (void *)0x4321);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_IDLE;
    esp32_send_at_command_async_fake.return_val = ESP32_TASK_STARTED;

    socket_disconnect(&client);

    Esp32AtCallback cb = esp32_send_at_command_async_fake.arg3_val;
    TEST_ASSERT_NOT_NULL(cb);

    cb(ESP32_OK, NULL, 0, &client);

    TEST_ASSERT_EQUAL(SOCKET_DISCONNECTED, client.connection_state);
    TEST_ASSERT_EQUAL(1, spy_connection_callback_fake.call_count);
    TEST_ASSERT_FALSE(spy_connection_callback_fake.arg0_val);
    TEST_ASSERT_EQUAL_PTR((void *)0x4321, spy_connection_callback_fake.arg1_val);
}

// socket_disconnect()
void GIVEN_NULL_ptr_WHEN_socket_disconnect_called_THEN_SOCKET_TASK_REJECTED_returned();
void GIVEN_client_in_invalid_state_WHEN_socket_disconnect_called_THEN_SOCKET_TASK_REJECTED_returned();
void GIVEN_client_already_disconnected_WHEN_socket_disconnect_called_THEN_SOCKET_TASK_REJECTED_returned();
void GIVEN_SOCKET_CONNECTED_state_WHEN_socket_disconnect_called_AND_scheduled_command_send_THEN_SOCKET_TASK_STARTED_returned_AND_connection_state_set_to_SOCKET_DISCONNECTING_SEND();
void WHEN_socket_disconnect_called_AND_esp_busy_THEN_SOCKET_TASK_BUSY_returned_AND_connection_state_stays_the_same();
void WHEN_socket_disconnect_called_AND_esp_rejected_send_THEN_SOCKET_TASK_REJECTED_returned_AND_connection_state_stays_the_same();

// socket_is_connected()
void GIVEN_NULL_ptr_WHEN_socket_is_connected_called_THEN_false_returned();
void GIVEN_client_in_SOCKET_CONNECTED_state_WHEN_socket_is_connected_called_THEN_true_returned();
void GIVEN_client_in_other_than_SOCKET_CONNECTED_state_WHEN_socket_is_connected_called_THEN_false_returned();

// socket_tick()
// SOCKET_DISCONNECTED
void GIVEN_SOCKET_DISCONNECTED_state_WHEN_socket_tick_called_THEN_state_stays_the_same();

// SOCKET_CONNECTING_SEND
void GIVEN_SOCKET_CONNECTING_SEND_state_WHEN_socket_tick_called_AND_esp_send_not_completed_THEN_connection_state_stays_the_same();
void GIVEN_SOCKET_CONNECTING_SEND_state_WHEN_socket_tick_called_AND_esp_send_returned_not_ok_status_THEN_connection_state_transtions_to_SOCKET_DISCONNECTED();
void GIVEN_SOCKET_CONNECTING_SEND_state_WHEN_socket_tick_called_AND_esp_receive_started_THEN_connection_state_transtions_to_SOCKET_CONNECTING_RECEIVE();
void GIVEN_SOCKET_CONNECTING_SEND_state_WHEN_socket_tick_called_AND_esp_receive_busy_THEN_connection_state_stays_the_same();
void GIVEN_SOCKET_CONNECTING_SEND_state_WHEN_socket_tick_called_AND_esp_receive_rejected_THEN_connection_state_transitions_to_SOCKET_DISCONNECTED();

// SOCKET_CONNECTING_RECEIVE
void GIVEN_SOCKET_CONNECTING_RECEIVE_state_WHEN_socket_tick_called_AND_esp_response_not_ready_THEN_connection_state_stays_the_same();
void GIVEN_SOCKET_CONNECTION_RECEIVE_state_WHEN_socket_tick_called_AND_esp_response_ready_AND_not_ok_THEN_connection_state_transtions_to_SOCKET_DISCONNECTED();
void GIVEN_SOCKET_CONNECTION_RECEIVE_state_WHEN_socket_tick_called_AND_esp_response_ready_AND_ok_THEN_sequence_numbers_are_reset_AND_connection_state_transtions_to_SOCKET_CONNECTED();

// SOCKET_DISCONNECTING_SEND
void GIVEN_SOCKET_DISCONNECTING_SEND_state_WHEN_socket_tick_called_AND_esp_send_not_completed_THEN_connection_state_stays_the_same();
void GIVEN_SOCKET_DISCONNECTING_SEND_state_WHEN_socket_tick_called_AND_esp_send_returned_not_ok_status_THEN_connection_state_transtions_to_SOCKET_CONNECTED();
void GIVEN_SOCKET_DISCONNECTING_SEND_state_WHEN_socket_tick_called_AND_esp_receive_started_THEN_connection_state_transtions_to_SOCKET_DISCONNECTING_RECEIVE();
void GIVEN_SOCKET_DISCONNECTION_SEND_state_WHEN_socket_tick_called_AND_esp_receive_busy_THEN_connection_state_stays_the_same();
void GIVEN_SOCKET_DISCONNECTION_SEND_state_WHEN_socket_tick_called_AND_esp_receive_rejected_THEN_connection_state_transitions_to_SOCKET_CONNECTED();

// SOCKET_DISCONNECTING_RECEIVE
void GIVEN_SOCKET_DISCONNECTING_RECEIVE_state_WHEN_socket_tick_called_AND_esp_response_not_ready_THEN_connection_state_stays_the_same();
void GIVEN_SOCKET_DISCONNECTING_RECEIVE_state_WHEN_socket_tick_called_AND_esp_response_ready_AND_not_ok_THEN_connection_state_transtions_to_SOCKET_CONNECTED();
void GIVEN_SOCKET_DISCONNECTING_RECEIVE_state_WHEN_socket_tick_called_AND_esp_response_ready_AND_ok_THEN_sequence_numbers_are_reset_AND_connection_state_transtions_to_SOCKET_DISCONNECTED();

// SOCKET_CONNECTED
// SOCKET_SENDING
void GIVEN_SOCKET_SENDING_state_WHEN_socket_tick_called_AND_esp_send_not_complete_THEN_state_stays_the_same();
void GIVEN_SOCKET_SENDING_state_WHEN_socket_tick_called_AND_esp_send_status_not_ok_THEN_state_transitions_to_SOCKET_IDLE();
void GIVEN_SOCKET_SENDING_state_WHEN_socket_tick_called_AND_esp_send_status_ok_AND_esp_receive_started_THEN_transitions_to_SOCKET_RECEIVING_STATUS();
void GIVEN_SOCKET_SENDING_state_WHEN_socket_tick_called_AND_esp_send_status_ok_AND_esp_receive_busy_THEN_state_stays_the_same();
void GIVEN_SOCKET_SENDING_state_WHEN_socket_tick_called_AND_esp_send_status_ok_AND_esp_receive_rejected_THEN_state_transtions_to_SOCKET_IDLE();

// SOCKET_RECEIVING_STATUS
void GIVEN_SOCKET_RECEIVING_STATUS_state_WHEN_socket_tick_called_AND_esp_response_not_ready_THEN_state_stays_the_same();
void GIVEN_SOCKET_RECEIVING_STATUS_state_WHEN_socket_tick_called_AND_esp_response_not_ok_THEN_state_transitions_to_SOCKET_IDLE();
void GIVEN_SOCKET_RECEIVING_STATUS_state_WHEN_socket_tick_called_AND_esp_response_ok_AND_received_valid_packet_THEN_state_transtions_to_SOCKET_PROCESSING_STATUS();
void GIVEN_SOCKET_RECEIVING_STATUS_state_WHEN_socket_tick_called_AND_esp_response_ok_AND_received_invalid_packet_THEN_state_transitions_to_SOCKET_IDLE();

// SOCKET_PROCESSING_STATUS
void GIVEN_SOCKET_PROCESSING_STATUS_state_AND_resend_counter_below_limit_WHEN_socket_tick_called_AND_crc_is_valid_AND_packet_type_RESEND_THEN_schedules_resend_of_last_send_packet_AND_transitions_to_SOCKET_SENDING_STATE_and_increments_resend_counter();
void GIVEN_SOCKET_PROCESSING_STATUS_state_AND_resend_counter_below_limit_WHEN_socket_tick_called_AND_crc_is_valid_AND_packet_type_RESEND_AND_esp_busy_THEN_state_stays_the_same_AND_resend_counter_not_incremented();
void GIVEN_SOCKET_PROCESSING_STATUS_state_AND_resend_counter_below_limit_WHEN_socket_tick_called_AND_crc_is_valid_AND_packet_type_RESEND_AND_esp_rejected_send_THEN_state_transtions_to_SOCKET_IDLE_AND_resend_counter_not_incremented();
void GIVEN_SOCKET_PROCESSING_STATUS_state_AND_resend_counter_hit_limit_WHEN_socket_tick_called_AND_crc_is_valid_AND_packet_type_RESEND_THEN_state_transtions_to_SOCKET_IDLE_AND_resend_counter_not_incremented();

void GIVEN_SOCKET_PROCESSING_STATUS_state_AND_resend_counter_below_limit_WHEN_socket_tick_called_AND_crc_is_invalid_THEN_schedules_resend_of_last_send_packet_AND_transitions_to_SOCKET_SENDING_STATE_and_increments_resend_counter();
void GIVEN_SOCKET_PROCESSING_STATUS_state_AND_resend_counter_below_limit_WHEN_socket_tick_called_AND_crc_is_invalid_AND_esp_busy_THEN_state_stays_the_same_AND_resend_counter_not_incremented();
void GIVEN_SOCKET_PROCESSING_STATUS_state_AND_resend_counter_below_limit_WHEN_socket_tick_called_AND_crc_is_invalid_AND_esp_rejected_send_THEN_state_transtions_to_SOCKET_IDLE_AND_resend_counter_not_incremented();
void GIVEN_SOCKET_PROCESSING_STATUS_state_AND_resend_counter_hit_limit_WHEN_socket_tick_called_AND_crc_is_invalid_THEN_state_transtions_to_SOCKET_IDLE_AND_resend_counter_not_incremented();

void GIVEN_SOCKET_PROCESSING_STATUS_state_WHEN_socket_tick_called_AND_crc_is_valid_AND_packet_is_not_ACK_THEN_state_transitions_to_SOCKET_RECEIVE_STATUS();
void GIVEN_SOCKET_PROCESSING_STATUS_state_WHEN_socket_tick_called_AND_crc_is_valid_AND_packet_is_ACK_AND_packet_sequence_number_matches_client_sequence_number_THEN_state_transitions_to_SOCKET_IDLE_AND_sequence_number_not_incremented();
void GIVEN_SOCKET_PROCESSING_STATUS_state_WHEN_socket_tick_called_AND_crc_is_valid_AND_packet_is_ACK_AND_packet_sequence_number_does_not_match_client_sequence_number_THEN_state_transitions_to_SOCKET_RECEIVING_STATUS_AND_sequence_number_not_incremented();

// SOCKET_RECEIVEING
void GIVEN_SOCKET_RECEIVING_state_WHEN_socket_tick_called_AND_esp_response_not_ready_THEN_state_stays_the_same();
void GIVEN_SOCKET_RECEIVING_state_WHEN_socket_tick_called_AND_esp_response_not_ok_THEN_state_transitions_to_SOCKET_IDLE();
void GIVEN_SOCKET_RECEIVING_state_WHEN_socket_tick_called_AND_esp_response_ok_AND_failed_to_parse_packet_THEN_state_transitions_to_SOCKET_IDLE();
void GIVEN_SOCKET_RECEIVING_state_WHEN_socket_tick_called_AND_esp_response_ok_THEN_state_transitions_to_SOCKET_PROCESSING_RECEIVED_PACKET_AND_sets_received_packet();

// SOCKET_PROCESSING_RECEIVED_PACKET
void GIVEN_SOCKET_PROCESSING_RECEIVED_PACKET_state_WHEN_socket_tick_called_AND_crc_invalid_AND_esp_send_busy_THEN_state_stays_the_same();
void GIVEN_SOCKET_PROCESSING_RECEIVED_PACKET_state_WHEN_socket_tick_called_AND_crc_invalid_AND_esp_send_rejected_THEN_state_transitions_to_SOCKET_IDLE();
void GIVEN_SOCKET_PROCESSING_RECEIVED_PACKET_state_WHEN_socket_tick_called_AND_crc_invalid_AND_esp_send_started_THEN_state_transitions_to_SOCKET_RECEIVING();
void GIVEN_SOCKET_PROCESSING_RECEIVED_PACKET_state_WHEN_socket_tick_called_AND_received_packet_not_DATA_THEN_state_transitions_to_SOCKET_RECEIVING();
void GIVEN_SOCKET_PROCESSING_RECEIVED_PACKET_state_WHEN_socket_tick_called_AND_client_last_received_sequence_number_matches_packet_sequence_number_AND_esp_send_scheduled_THEN_state_transitions_to_SOCKET_RECEIVING();
void GIVEN_SOCKET_PROCESSING_RECEIVED_PACKET_state_WHEN_socket_tick_called_AND_client_last_received_sequence_number_matches_packet_sequence_number_AND_esp_send_busy_THEN_state_stays_the_same();
void GIVEN_SOCKET_PROCESSING_RECEIVED_PACKET_state_WHEN_socket_tick_called_AND_client_last_received_sequence_number_matches_packet_sequence_number_AND_esp_send_rejected_THEN_state_transitions_to_SOCKET_IDLE();
void GIVEN_SOCKET_PROCESSING_RECEIVED_PACKET_state_WHEN_socket_tick_called_AND_client_last_received_sequence_number_does_not_match_packet_sequence_number_AND_esp_send_scheduled_THEN_state_transitions_to_SOCKET_IDLE();
void GIVEN_SOCKET_PROCESSING_RECEIVED_PACKET_state_WHEN_socket_tick_called_AND_client_last_received_sequence_number_does_not_match_packet_sequence_number_AND_esp_send_busy_THEN_state_stays_the_same();
void GIVEN_SOCKET_PROCESSING_RECEIVED_PACKET_state_WHEN_socket_tick_called_AND_client_last_received_sequence_number_does_not_match_packet_sequence_number_AND_esp_send_rejected_THEN_state_transitions_to_SOCKET_IDLE();

int main() {
    UNITY_BEGIN();

    printf("[socket_init()]-------------------------------------\n");
    RUN_TEST(GIVEN_NULL_ptrs_WHEN_socket_init_called_THEN_false_returned);
    RUN_TEST(GIVEN_framer_init_fails_WHEN_socket_init_called_THEN_false_returned);
    RUN_TEST(WHEN_socket_init_called_THEN_true_returned_AND_fields_set_correctly);
    printf("\n");

    printf("[socket_connect()]----------------------------------\n");
    RUN_TEST(GIVEN_NULL_ptrs_WHEN_socket_connect_called_THEN_SOCKET_TASK_REJECTED_returned);
    RUN_TEST(GIVEN_client_in_invalid_state_WHEN_socket_connect_called_THEN_SOCKET_TASK_REJECTED_returned);
    RUN_TEST(GIVEN_client_already_connected_WHEN_socket_connect_called_THEN_SOCKET_TASK_REJECTED_returned);
    RUN_TEST(WHEN_socket_connect_called_THEN_send_command_set_properly);
    RUN_TEST(WHEN_socket_connect_called_AND_scheduled_command_send_THEN_SOCKET_TASK_STARTED_returned_AND_connection_state_set_to_SOCKET_CONNECTING_SEND);
    RUN_TEST(WHEN_socket_connect_called_AND_esp_busy_THEN_SOCKET_TASK_BUSY_returned_AND_connection_state_stays_the_same);
    RUN_TEST(WHEN_socket_connect_called_AND_esp_rejected_send_THEN_SOCKET_TASK_REJECTED_returned_AND_connection_state_stays_the_same);
    printf("\n");

    printf("[socket_connection callbacks]--------------------------\n");
    RUN_TEST(GIVEN_SOCKET_CONNECTING_state_WHEN_on_connect_response_receives_OK_THEN_transitions_to_CONNECTED_AND_connection_callback_fired);
    RUN_TEST(GIVEN_SOCKET_CONNECTING_state_WHEN_on_connect_response_receives_error_THEN_transitions_to_DISCONNECTED_AND_connection_callback_fired);
    RUN_TEST(GIVEN_dummy_esp32_WHEN_network_event_TCP_CONNECTED_received_THEN_transitions_to_CONNECTED_AND_callback_fired);
    RUN_TEST(GIVEN_CONNECTED_state_WHEN_network_event_TCP_DISCONNECTED_received_THEN_transitions_to_DISCONNECTED_AND_callback_fired);
    RUN_TEST(GIVEN_client_sending_WHEN_disconnected_THEN_send_callback_aborted_with_ERROR_AND_state_reset_to_IDLE);
    RUN_TEST(GIVEN_SOCKET_DISCONNECTING_state_WHEN_on_disconnect_response_invoked_with_error_THEN_still_transitions_to_DISCONNECTED);
    RUN_TEST(GIVEN_socket_is_connected_called_WHEN_various_states_provided_THEN_expected_boolean_returned);
    printf("\n");

    printf("[socket_disconnect()]-------------------------------\n");
    RUN_TEST(GIVEN_NULL_ptr_WHEN_socket_disconnect_called_THEN_SOCKET_TASK_REJECTED_returned);
    RUN_TEST(GIVEN_client_in_invalid_state_WHEN_socket_disconnect_called_THEN_SOCKET_TASK_REJECTED_returned);
    RUN_TEST(GIVEN_client_already_disconnected_WHEN_socket_disconnect_called_THEN_SOCKET_TASK_REJECTED_returned);
    RUN_TEST(GIVEN_SOCKET_CONNECTED_state_WHEN_socket_disconnect_called_AND_scheduled_command_send_THEN_SOCKET_TASK_STARTED_returned_AND_connection_state_set_to_SOCKET_DISCONNECTING_SEND);
    RUN_TEST(WHEN_socket_disconnect_called_AND_esp_busy_THEN_SOCKET_TASK_BUSY_returned_AND_connection_state_stays_the_same);
    RUN_TEST(WHEN_socket_disconnect_called_AND_esp_rejected_send_THEN_SOCKET_TASK_REJECTED_returned_AND_connection_state_stays_the_same);
    RUN_TEST(GIVEN_SOCKET_DISCONNECTING_state_WHEN_on_disconnect_response_invoked_THEN_transitions_to_DISCONNECTED_AND_connection_callback_fired);
    printf("\n");
    
    return UNITY_END();
}

