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
FAKE_VOID_FUNC(esp32_reset_rx, Esp32 *);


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
    RESET_FAKE(esp32_reset_rx);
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

    TEST_ASSERT_EQUAL(SOCKET_TASK_REJECTED, socket_connect(NULL, "192.168.1.1", "8080", false));
    TEST_ASSERT_EQUAL(SOCKET_TASK_REJECTED, socket_connect(&client, NULL, "8080", false));
    TEST_ASSERT_EQUAL(SOCKET_TASK_REJECTED, socket_connect(&client, "192.168.1.1", NULL, false));

    TEST_ASSERT_EQUAL(0, esp32_send_at_command_async_fake.call_count);
}

void GIVEN_client_in_invalid_state_WHEN_socket_connect_called_THEN_SOCKET_TASK_BUSY_returned(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, NULL);

    // Any state other than SOCKET_IDLE must reject
    client.state = SOCKET_SENDING;

    SocketTaskStatus res = socket_connect(&client, "192.168.1.10", "5000", false);

    TEST_ASSERT_EQUAL(SOCKET_TASK_BUSY, res);
    TEST_ASSERT_EQUAL(SOCKET_DISCONNECTED, client.connection_state);
    TEST_ASSERT_EQUAL(0, esp32_send_at_command_async_fake.call_count);
}

void GIVEN_client_already_connected_WHEN_socket_connect_called_THEN_SOCKET_TASK_REJECTED_returned(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, NULL);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_IDLE;

    SocketTaskStatus res = socket_connect(&client, "10.0.0.1", "1234", false);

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

    socket_connect(&client, ip, port, false);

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

    SocketTaskStatus res = socket_connect(&client, "192.168.1.1", "80", false);

    TEST_ASSERT_EQUAL(SOCKET_TASK_STARTED, res);
    TEST_ASSERT_EQUAL(SOCKET_CONNECTING, client.connection_state);
}

void WHEN_socket_connect_called_AND_esp_busy_THEN_SOCKET_TASK_BUSY_returned_AND_connection_state_stays_the_same(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, NULL);
    esp32_send_at_command_async_fake.return_val = ESP32_TASK_BUSY;

    SocketTaskStatus res = socket_connect(&client, "192.168.1.1", "80", false);

    TEST_ASSERT_EQUAL(SOCKET_TASK_BUSY, res);
    TEST_ASSERT_EQUAL(SOCKET_DISCONNECTED, client.connection_state);
}

void WHEN_socket_connect_called_AND_esp_rejected_send_THEN_SOCKET_TASK_REJECTED_returned_AND_connection_state_stays_the_same(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, NULL);
    esp32_send_at_command_async_fake.return_val = ESP32_TASK_REJECTED;

    SocketTaskStatus res = socket_connect(&client, "192.168.1.1", "80", false);

    TEST_ASSERT_EQUAL(SOCKET_TASK_REJECTED, res);
    TEST_ASSERT_EQUAL(SOCKET_DISCONNECTED, client.connection_state);
}

void GIVEN_SOCKET_CONNECTING_state_WHEN_on_connect_response_receives_OK_THEN_transitions_to_CONNECTED_AND_connection_callback_fired(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, (void *)0x1234);
    socket_connect(&client, "192.168.1.1", "80", false);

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
    socket_connect(&client, "192.168.1.1", "80", false);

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

void GIVEN_SOCKET_DISCONNECTING_state_WHEN_on_disconnect_response_invoked_with_error_THEN_connection_state_preserved(void)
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

    TEST_ASSERT_EQUAL(SOCKET_CONNECTED, client.connection_state);
    TEST_ASSERT_EQUAL(0, spy_connection_callback_fake.call_count);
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

void GIVEN_client_in_invalid_state_WHEN_socket_disconnect_called_THEN_SOCKET_TASK_BUSY_returned(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, NULL);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_SENDING;

    SocketTaskStatus res = socket_disconnect(&client);

    TEST_ASSERT_EQUAL(SOCKET_TASK_BUSY, res);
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

    char expected_cmd[] = "AT+CIPCLOSE\r\n";
    uint16_t expected_len = sizeof(expected_cmd) - 1;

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

void GIVEN_invalid_arguments_WHEN_socket_send_called_THEN_SOCKET_TASK_REJECTED_returned(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, NULL);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_IDLE;

    uint8_t dummy_data[] = "hello";

    // client == NULL
    TEST_ASSERT_EQUAL(SOCKET_TASK_REJECTED, socket_send(NULL, dummy_data, 5, spy_send_callback));

    // data == NULL
    TEST_ASSERT_EQUAL(SOCKET_TASK_REJECTED, socket_send(&client, NULL, 5, spy_send_callback));

    // length == 0
    TEST_ASSERT_EQUAL(SOCKET_TASK_REJECTED, socket_send(&client, dummy_data, 0, spy_send_callback));

    // callback == NULL
    TEST_ASSERT_EQUAL(SOCKET_TASK_REJECTED, socket_send(&client, dummy_data, 5, NULL));

    TEST_ASSERT_EQUAL(0, esp32_send_binary_async_fake.call_count);
}

void GIVEN_client_not_connected_WHEN_socket_send_called_THEN_SOCKET_TASK_REJECTED_returned(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, NULL);
    client.connection_state = SOCKET_DISCONNECTED;
    client.state = SOCKET_IDLE;

    uint8_t dummy_data[] = "hello";
    SocketTaskStatus res = socket_send(&client, dummy_data, 5, spy_send_callback);

    TEST_ASSERT_EQUAL(SOCKET_TASK_REJECTED, res);
    TEST_ASSERT_EQUAL(0, esp32_send_binary_async_fake.call_count);
}

void GIVEN_client_not_in_IDLE_state_WHEN_socket_send_called_THEN_SOCKET_TASK_BUSY_returned(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, NULL);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_SENDING;

    uint8_t dummy_data[] = "hello";
    SocketTaskStatus res = socket_send(&client, dummy_data, 5, spy_send_callback);

    TEST_ASSERT_EQUAL(SOCKET_TASK_BUSY, res);
    TEST_ASSERT_EQUAL(0, esp32_send_binary_async_fake.call_count);
}

void GIVEN_packet_serialization_fails_WHEN_socket_send_called_THEN_SOCKET_TASK_REJECTED_returned(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, NULL);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_IDLE;

    uint8_t dummy_data[] = "hello";

    packet_create_data_fake.return_val = false;
    TEST_ASSERT_EQUAL(SOCKET_TASK_REJECTED, socket_send(&client, dummy_data, 5, spy_send_callback));
    TEST_ASSERT_EQUAL(0, esp32_send_binary_async_fake.call_count);

    packet_create_data_fake.return_val = true;
    packet_to_bytes_fake.return_val = false;
    TEST_ASSERT_EQUAL(SOCKET_TASK_REJECTED, socket_send(&client, dummy_data, 5, spy_send_callback));
    TEST_ASSERT_EQUAL(0, esp32_send_binary_async_fake.call_count);
}

static bool custom_packet_to_bytes(const Packet *pkt, uint8_t *buf, uint16_t max_len, uint16_t *out_len)
{
    (void)pkt;
    (void)buf;
    (void)max_len;
    *out_len = 10;
    return true;
}

void GIVEN_valid_state_WHEN_socket_send_called_AND_esp_starts_task_THEN_transitions_to_SENDING_AND_fields_updated(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, NULL);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_IDLE;
    client.sequence_number = 3;

    packet_to_bytes_fake.custom_fake = custom_packet_to_bytes;
    esp32_send_binary_async_fake.return_val = ESP32_TASK_STARTED;

    uint8_t dummy_data[] = "payload";
    SocketTaskStatus res = socket_send(&client, dummy_data, sizeof(dummy_data), spy_send_callback);

    TEST_ASSERT_EQUAL(SOCKET_TASK_STARTED, res);
    TEST_ASSERT_EQUAL(SOCKET_SENDING, client.state);
    TEST_ASSERT_EQUAL_PTR(spy_send_callback, client.send_callback);
    TEST_ASSERT_EQUAL(0, client.resend_counter);
    TEST_ASSERT_EQUAL(3, client.last_send_sequence_number);
    TEST_ASSERT_EQUAL(4, client.sequence_number);
    TEST_ASSERT_EQUAL(10, client.send_length);

    TEST_ASSERT_EQUAL(1, esp32_send_binary_async_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(&dummy_esp32, esp32_send_binary_async_fake.arg0_val);
    TEST_ASSERT_EQUAL_PTR(client.send_buffer, esp32_send_binary_async_fake.arg1_val);
    TEST_ASSERT_EQUAL(10, esp32_send_binary_async_fake.arg2_val);
    TEST_ASSERT_NOT_NULL(esp32_send_binary_async_fake.arg3_val);
    TEST_ASSERT_EQUAL(5000, esp32_send_binary_async_fake.arg4_val);
}

void GIVEN_valid_state_WHEN_socket_send_called_AND_esp_busy_THEN_SOCKET_TASK_BUSY_returned(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, NULL);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_IDLE;
    esp32_send_binary_async_fake.return_val = ESP32_TASK_BUSY;

    uint8_t dummy_data[] = "payload";
    SocketTaskStatus res = socket_send(&client, dummy_data, sizeof(dummy_data), spy_send_callback);

    TEST_ASSERT_EQUAL(SOCKET_TASK_BUSY, res);
    TEST_ASSERT_EQUAL(SOCKET_IDLE, client.state);
    TEST_ASSERT_NULL(client.send_callback);
}

void GIVEN_valid_state_WHEN_socket_send_called_AND_esp_rejected_THEN_SOCKET_TASK_REJECTED_returned(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, NULL);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_IDLE;
    esp32_send_binary_async_fake.return_val = ESP32_TASK_REJECTED;

    uint8_t dummy_data[] = "payload";
    SocketTaskStatus res = socket_send(&client, dummy_data, sizeof(dummy_data), spy_send_callback);

    TEST_ASSERT_EQUAL(SOCKET_TASK_REJECTED, res);
    TEST_ASSERT_EQUAL(SOCKET_IDLE, client.state);
    TEST_ASSERT_NULL(client.send_callback);
}

void GIVEN_SOCKET_SENDING_state_WHEN_on_send_invoked_with_OK_THEN_transitions_to_RECEIVING_STATUS_AND_timestamp_recorded(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, NULL);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_IDLE;

    uint8_t dummy_data[] = "payload";
    socket_send(&client, dummy_data, sizeof(dummy_data), spy_send_callback);

    Esp32AtCallback cb = esp32_send_binary_async_fake.arg3_val;
    TEST_ASSERT_NOT_NULL(cb);

    HAL_GetTick_fake.return_val = 3500;

    cb(ESP32_OK, NULL, 0, &client);

    TEST_ASSERT_EQUAL(SOCKET_RECEIVING_STATUS, client.state);
    TEST_ASSERT_EQUAL(3500, client.last_send_timestamp_ms);
    TEST_ASSERT_EQUAL(0, spy_send_callback_fake.call_count); // Czekamy na status (ACK/RESEND), więc callback klienta jeszcze nie odpala
}

void GIVEN_SOCKET_SENDING_state_WHEN_on_send_invoked_with_TIMEOUT_THEN_resets_to_IDLE_AND_send_callback_fired_with_TIMEOUT(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, (void *)0x7777);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_IDLE;

    uint8_t dummy_data[] = "payload";
    socket_send(&client, dummy_data, sizeof(dummy_data), spy_send_callback);

    Esp32AtCallback cb = esp32_send_binary_async_fake.arg3_val;
    TEST_ASSERT_NOT_NULL(cb);

    cb(ESP32_TIMEOUT, NULL, 0, &client);

    TEST_ASSERT_EQUAL(SOCKET_IDLE, client.state);
    TEST_ASSERT_NULL(client.send_callback);
    TEST_ASSERT_EQUAL(1, spy_send_callback_fake.call_count);
    TEST_ASSERT_EQUAL(SOCKET_STATUS_TIMEOUT, spy_send_callback_fake.arg0_val);
    TEST_ASSERT_EQUAL_PTR((void *)0x7777, spy_send_callback_fake.arg1_val);
}

void GIVEN_SOCKET_SENDING_state_WHEN_on_send_invoked_with_ERROR_THEN_resets_to_IDLE_AND_send_callback_fired_with_ERROR(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, (void *)0x8888);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_IDLE;

    uint8_t dummy_data[] = "payload";
    socket_send(&client, dummy_data, sizeof(dummy_data), spy_send_callback);

    Esp32AtCallback cb = esp32_send_binary_async_fake.arg3_val;
    TEST_ASSERT_NOT_NULL(cb);

    cb(ESP32_ERROR, NULL, 0, &client);

    TEST_ASSERT_EQUAL(SOCKET_IDLE, client.state);
    TEST_ASSERT_NULL(client.send_callback);
    TEST_ASSERT_EQUAL(1, spy_send_callback_fake.call_count);
    TEST_ASSERT_EQUAL(SOCKET_STATUS_ERROR, spy_send_callback_fake.arg0_val);
    TEST_ASSERT_EQUAL_PTR((void *)0x8888, spy_send_callback_fake.arg1_val);
}

void GIVEN_SOCKET_SENDING_state_WHEN_on_send_invoked_with_OVERFLOW_THEN_resets_to_IDLE_AND_send_callback_fired_with_OVERFLOW(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, (void *)0x9999);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_IDLE;

    uint8_t dummy_data[] = "payload";
    socket_send(&client, dummy_data, sizeof(dummy_data), spy_send_callback);

    Esp32AtCallback cb = esp32_send_binary_async_fake.arg3_val;
    TEST_ASSERT_NOT_NULL(cb);

    cb(ESP32_OVERFLOW, NULL, 0, &client);

    TEST_ASSERT_EQUAL(SOCKET_IDLE, client.state);
    TEST_ASSERT_NULL(client.send_callback);
    TEST_ASSERT_EQUAL(1, spy_send_callback_fake.call_count);
    TEST_ASSERT_EQUAL(SOCKET_STATUS_OVERFLOW, spy_send_callback_fake.arg0_val);
    TEST_ASSERT_EQUAL_PTR((void *)0x9999, spy_send_callback_fake.arg1_val);
}

void GIVEN_NULL_client_WHEN_socket_tick_called_THEN_returns_safely(void)
{
    socket_tick(NULL);

    TEST_ASSERT_EQUAL(0, esp32_tick_fake.call_count);
    TEST_ASSERT_EQUAL(0, framer_get_packet_fake.call_count);
}

void GIVEN_client_disconnected_WHEN_socket_tick_called_THEN_only_esp32_tick_invoked(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, NULL);
    client.connection_state = SOCKET_DISCONNECTED;
    client.state = SOCKET_IDLE;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(1, esp32_tick_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(&dummy_esp32, esp32_tick_fake.arg0_val);
    TEST_ASSERT_EQUAL(0, framer_get_packet_fake.call_count);
}

void GIVEN_ipd_callback_invoked_WHEN_bytes_received_THEN_fed_into_framer(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, NULL);

    uint8_t payload[] = "streamed_ipd_data";
    dummy_esp32.ipd_callback(payload, sizeof(payload), dummy_esp32.context);

    TEST_ASSERT_EQUAL(1, framer_feed_bytes_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(&client.framer, framer_feed_bytes_fake.arg0_val);
    TEST_ASSERT_EQUAL_PTR(payload, framer_feed_bytes_fake.arg1_val);
    TEST_ASSERT_EQUAL(sizeof(payload), framer_feed_bytes_fake.arg2_val);
}

void GIVEN_SOCKET_IDLE_and_no_packet_in_framer_WHEN_socket_tick_called_THEN_state_stays_IDLE(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, NULL);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_IDLE;
    framer_get_packet_fake.return_val = false;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_IDLE, client.state);
    TEST_ASSERT_EQUAL(1, framer_get_packet_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(&client.framer, framer_get_packet_fake.arg0_val);
    TEST_ASSERT_EQUAL_PTR(&client.received_packet, framer_get_packet_fake.arg1_val);
    TEST_ASSERT_EQUAL(0, framer_consume_packet_fake.call_count);
    TEST_ASSERT_EQUAL(1, esp32_tick_fake.call_count);
}

static uint8_t dummy_packet_payload[4];
static bool custom_framer_get_packet_DATA(Framer *framer, Packet *packet)
{
    (void)framer;
    memcpy(dummy_packet_payload, "1234", 4);
    packet->type = DATA;
    packet->sequence_number = 1;
    packet->length = 4;
    packet->data = dummy_packet_payload;
    return true;
}
void GIVEN_SOCKET_IDLE_and_DATA_packet_available_WHEN_socket_tick_called_THEN_transitions_to_PROCESSING_RECEIVED_PACKET(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, NULL);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_IDLE;

    framer_get_packet_fake.custom_fake = custom_framer_get_packet_DATA;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_PROCESSING_RECEIVED_PACKET, client.state);
    TEST_ASSERT_EQUAL(1, framer_get_packet_fake.call_count);
    TEST_ASSERT_EQUAL(0, framer_consume_packet_fake.call_count);
    TEST_ASSERT_EQUAL(1, esp32_tick_fake.call_count);
}

static bool custom_framer_get_packet_ACK(Framer *framer, Packet *packet)
{
    (void)framer;
    packet->type = ACK;
    packet->sequence_number = 1;
    packet->length = 0;
    return true;
}

void GIVEN_SOCKET_IDLE_and_non_DATA_packet_available_WHEN_socket_tick_called_THEN_packet_consumed_AND_state_stays_IDLE(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, NULL);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_IDLE;

    framer_get_packet_fake.custom_fake = custom_framer_get_packet_ACK;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_IDLE, client.state);
    TEST_ASSERT_EQUAL(1, framer_get_packet_fake.call_count);
    TEST_ASSERT_EQUAL(1, framer_consume_packet_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(&client.framer, framer_consume_packet_fake.arg0_val);
    TEST_ASSERT_EQUAL(1, esp32_tick_fake.call_count);
}

static uint8_t rx_test_data[] = "hello_world";

void GIVEN_PROCESSING_RECEIVED_PACKET_WHEN_crc_invalid_THEN_sends_RESEND_AND_consumes_packet(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, (void *)0x1111);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_PROCESSING_RECEIVED_PACKET;

    client.received_packet.type = DATA;
    client.received_packet.sequence_number = 5;
    client.received_packet.data = rx_test_data;
    client.received_packet.length = sizeof(rx_test_data);

    packet_verify_crc_fake.return_val = false;
    esp32_send_binary_async_fake.return_val = ESP32_TASK_STARTED;

    socket_tick(&client);

    // Verify CRC was checked
    TEST_ASSERT_EQUAL(1, packet_verify_crc_fake.call_count);

    // Verify RESEND status packet creation with sequence 0
    TEST_ASSERT_EQUAL(1, packet_create_status_fake.call_count);
    TEST_ASSERT_EQUAL(RESEND, packet_create_status_fake.arg1_val);
    TEST_ASSERT_EQUAL(0, packet_create_status_fake.arg2_val);

    // Verify binary transmission initiated for status packet
    TEST_ASSERT_EQUAL(1, esp32_send_binary_async_fake.call_count);
    TEST_ASSERT_EQUAL(SOCKET_SENDING, client.state);
    TEST_ASSERT_EQUAL(SOCKET_IDLE, client.on_status_send);

    // Verify packet consumed from framer
    TEST_ASSERT_EQUAL(1, framer_consume_packet_fake.call_count);

    // Data callback should NOT be called
    TEST_ASSERT_EQUAL(0, spy_data_callback_fake.call_count);
}

void GIVEN_PROCESSING_RECEIVED_PACKET_WHEN_type_is_not_DATA_THEN_consumes_packet_AND_transitions_to_IDLE(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, (void *)0x2222);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_PROCESSING_RECEIVED_PACKET;

    client.received_packet.type = CMD; // Unsupported / non-DATA
    packet_verify_crc_fake.return_val = true;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(1, framer_consume_packet_fake.call_count);
    TEST_ASSERT_EQUAL(SOCKET_IDLE, client.state);
    TEST_ASSERT_EQUAL(0, esp32_send_binary_async_fake.call_count);
    TEST_ASSERT_EQUAL(0, spy_data_callback_fake.call_count);
}

void GIVEN_PROCESSING_RECEIVED_PACKET_WHEN_duplicate_sequence_number_THEN_re_acks_AND_consumes_packet_WITHOUT_data_callback(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, (void *)0x3333);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_PROCESSING_RECEIVED_PACKET;
    client.last_received_sequence_number = 7;

    // Duplicate sequence number incoming
    client.received_packet.type = DATA;
    client.received_packet.sequence_number = 7;
    client.received_packet.data = rx_test_data;
    client.received_packet.length = sizeof(rx_test_data);

    packet_verify_crc_fake.return_val = true;
    esp32_send_binary_async_fake.return_val = ESP32_TASK_STARTED;

    socket_tick(&client);

    // Verify ACK created with duplicated sequence number
    TEST_ASSERT_EQUAL(1, packet_create_status_fake.call_count);
    TEST_ASSERT_EQUAL(ACK, packet_create_status_fake.arg1_val);
    TEST_ASSERT_EQUAL(7, packet_create_status_fake.arg2_val);

    // Verify status send triggered
    TEST_ASSERT_EQUAL(1, esp32_send_binary_async_fake.call_count);
    TEST_ASSERT_EQUAL(SOCKET_SENDING, client.state);
    TEST_ASSERT_EQUAL(SOCKET_IDLE, client.on_status_send);

    // Verify packet consumed and sequence NOT updated
    TEST_ASSERT_EQUAL(1, framer_consume_packet_fake.call_count);
    TEST_ASSERT_EQUAL(7, client.last_received_sequence_number);

    // Data callback must NOT be fired for duplicates
    TEST_ASSERT_EQUAL(0, spy_data_callback_fake.call_count);
}

void GIVEN_PROCESSING_RECEIVED_PACKET_WHEN_new_packet_received_THEN_sends_ACK_AND_invokes_data_callback(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, (void *)0x4444);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_PROCESSING_RECEIVED_PACKET;
    client.last_received_sequence_number = 7;

    client.received_packet.type = DATA;
    client.received_packet.sequence_number = 8;
    client.received_packet.data = rx_test_data;
    client.received_packet.length = sizeof(rx_test_data);

    packet_verify_crc_fake.return_val = true;
    esp32_send_binary_async_fake.return_val = ESP32_TASK_STARTED;

    socket_tick(&client);

    // Verify ACK created with sequence number 8
    TEST_ASSERT_EQUAL(1, packet_create_status_fake.call_count);
    TEST_ASSERT_EQUAL(ACK, packet_create_status_fake.arg1_val);
    TEST_ASSERT_EQUAL(8, packet_create_status_fake.arg2_val);

    // Verify transmission initiated
    TEST_ASSERT_EQUAL(1, esp32_send_binary_async_fake.call_count);
    TEST_ASSERT_EQUAL(SOCKET_SENDING, client.state);
    TEST_ASSERT_EQUAL(SOCKET_IDLE, client.on_status_send);

    // Verify sequence updated and packet consumed
    TEST_ASSERT_EQUAL(8, client.last_received_sequence_number);
    TEST_ASSERT_EQUAL(1, framer_consume_packet_fake.call_count);

    // Verify data callback received payload
    TEST_ASSERT_EQUAL(1, spy_data_callback_fake.call_count);
    TEST_ASSERT_EQUAL(SOCKET_STATUS_OK, spy_data_callback_fake.arg0_val);
    TEST_ASSERT_EQUAL_PTR(rx_test_data, spy_data_callback_fake.arg1_val);
    TEST_ASSERT_EQUAL(sizeof(rx_test_data), spy_data_callback_fake.arg2_val);
    TEST_ASSERT_EQUAL_PTR((void *)0x4444, spy_data_callback_fake.arg3_val);
}

void GIVEN_PROCESSING_RECEIVED_PACKET_WHEN_packet_create_status_fails_THEN_transitions_to_IDLE_AND_packet_not_consumed(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, (void *)0x1234);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_PROCESSING_RECEIVED_PACKET;

    client.received_packet.type = DATA;
    client.received_packet.sequence_number = 2;
    client.received_packet.data = rx_test_data;
    client.received_packet.length = sizeof(rx_test_data);

    packet_verify_crc_fake.return_val = true;
    packet_create_status_fake.return_val = false; // Simulation of status creation failure

    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_IDLE, client.state);
    TEST_ASSERT_EQUAL(0, framer_consume_packet_fake.call_count);
    TEST_ASSERT_EQUAL(0, esp32_send_binary_async_fake.call_count);
    TEST_ASSERT_EQUAL(0, spy_data_callback_fake.call_count);
}

void GIVEN_PROCESSING_RECEIVED_PACKET_WHEN_packet_to_bytes_fails_THEN_transitions_to_IDLE_AND_packet_not_consumed(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, (void *)0x1234);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_PROCESSING_RECEIVED_PACKET;

    client.received_packet.type = DATA;
    client.received_packet.sequence_number = 2;
    client.received_packet.data = rx_test_data;
    client.received_packet.length = sizeof(rx_test_data);

    packet_verify_crc_fake.return_val = true;
    packet_create_status_fake.return_val = true;
    packet_to_bytes_fake.return_val = false; // Simulation of serialization failure

    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_IDLE, client.state);
    TEST_ASSERT_EQUAL(0, framer_consume_packet_fake.call_count);
    TEST_ASSERT_EQUAL(0, esp32_send_binary_async_fake.call_count);
    TEST_ASSERT_EQUAL(0, spy_data_callback_fake.call_count);
}

void GIVEN_PROCESSING_RECEIVED_PACKET_WHEN_status_send_rejected_THEN_transitions_to_IDLE_AND_packet_not_consumed(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, (void *)0x1234);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_PROCESSING_RECEIVED_PACKET;

    client.received_packet.type = DATA;
    client.received_packet.sequence_number = 2;
    client.received_packet.data = rx_test_data;
    client.received_packet.length = sizeof(rx_test_data);

    packet_verify_crc_fake.return_val = true;
    packet_create_status_fake.return_val = true;
    packet_to_bytes_fake.return_val = true;
    esp32_send_binary_async_fake.return_val = ESP32_TASK_REJECTED;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_IDLE, client.state);
    TEST_ASSERT_EQUAL(0, framer_consume_packet_fake.call_count);
    TEST_ASSERT_EQUAL(0, spy_data_callback_fake.call_count);
}

void GIVEN_status_packet_sending_WHEN_on_send_status_packet_called_with_OK_THEN_transitions_to_on_status_send_state(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, NULL);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_PROCESSING_RECEIVED_PACKET;

    client.received_packet.type = DATA;
    client.received_packet.sequence_number = 4;
    client.received_packet.data = rx_test_data;
    client.received_packet.length = sizeof(rx_test_data);

    packet_verify_crc_fake.return_val = true;
    esp32_send_binary_async_fake.return_val = ESP32_TASK_STARTED;

    socket_tick(&client);
    TEST_ASSERT_EQUAL(SOCKET_SENDING, client.state);

    // Retrieve captured on_send_status_packet callback
    Esp32AtCallback cb = esp32_send_binary_async_fake.arg3_val;
    TEST_ASSERT_NOT_NULL(cb);

    cb(ESP32_OK, NULL, 0, &client);

    TEST_ASSERT_EQUAL(SOCKET_IDLE, client.state);
}

void GIVEN_status_packet_sending_WHEN_on_send_status_packet_called_with_ERROR_THEN_transitions_to_IDLE(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, NULL);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_PROCESSING_RECEIVED_PACKET;

    client.received_packet.type = DATA;
    client.received_packet.sequence_number = 4;
    client.received_packet.data = rx_test_data;
    client.received_packet.length = sizeof(rx_test_data);

    packet_verify_crc_fake.return_val = true;
    esp32_send_binary_async_fake.return_val = ESP32_TASK_STARTED;

    socket_tick(&client);
    TEST_ASSERT_EQUAL(SOCKET_SENDING, client.state);

    Esp32AtCallback cb = esp32_send_binary_async_fake.arg3_val;
    TEST_ASSERT_NOT_NULL(cb);

    cb(ESP32_ERROR, NULL, 0, &client);

    TEST_ASSERT_EQUAL(SOCKET_IDLE, client.state);
}

void GIVEN_SOCKET_SENDING_state_WHEN_socket_tick_called_THEN_waits_for_completion_AND_state_unchanged(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, NULL);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_SENDING;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_SENDING, client.state);
    TEST_ASSERT_EQUAL(0, framer_get_packet_fake.call_count);
    TEST_ASSERT_EQUAL(1, esp32_tick_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(&dummy_esp32, esp32_tick_fake.arg0_val);
}

void GIVEN_SOCKET_RECEIVING_STATUS_and_packet_available_WHEN_socket_tick_called_THEN_transitions_to_PROCESSING_STATUS(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, NULL);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_RECEIVING_STATUS;
    client.last_send_timestamp_ms = 1000;
    HAL_GetTick_fake.return_val = 2000;

    framer_get_packet_fake.return_val = true;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_PROCESSING_STATUS, client.state);
    TEST_ASSERT_EQUAL(1, framer_get_packet_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(&client.framer, framer_get_packet_fake.arg0_val);
    TEST_ASSERT_EQUAL_PTR(&client.received_packet, framer_get_packet_fake.arg1_val);
    TEST_ASSERT_EQUAL(0, framer_consume_packet_fake.call_count);
}

void GIVEN_SOCKET_RECEIVING_STATUS_and_no_packet_WHEN_within_timeout_THEN_state_stays_RECEIVING_STATUS(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, NULL);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_RECEIVING_STATUS;
    client.last_send_timestamp_ms = 1000;

    // 4999 ms elapsed (< 5000 ms threshold)
    HAL_GetTick_fake.return_val = 5999;
    framer_get_packet_fake.return_val = false;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_RECEIVING_STATUS, client.state);
    TEST_ASSERT_EQUAL(1, framer_get_packet_fake.call_count);
    TEST_ASSERT_EQUAL(0, spy_send_callback_fake.call_count);
    TEST_ASSERT_EQUAL(0, spy_connection_callback_fake.call_count);
}

void GIVEN_SOCKET_RECEIVING_STATUS_and_timeout_exceeded_WHEN_resend_counter_below_max_THEN_transitions_to_STARTING_RESEND(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, NULL);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_RECEIVING_STATUS;
    client.last_send_timestamp_ms = 1000;
    client.resend_counter = 4; // Below MAX_RESEND_COUNT (5)

    // > 5000 ms elapsed
    HAL_GetTick_fake.return_val = 6001;
    framer_get_packet_fake.return_val = false;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_STARTING_RESEND, client.state);
    TEST_ASSERT_EQUAL(0, spy_send_callback_fake.call_count);
    TEST_ASSERT_EQUAL(0, spy_connection_callback_fake.call_count);
}

void GIVEN_SOCKET_RECEIVING_STATUS_and_timeout_exceeded_WHEN_resend_counter_reaches_max_THEN_aborts_send_AND_disconnects(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, (void *)0xABCD);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_RECEIVING_STATUS;
    client.send_callback = spy_send_callback;
    client.last_send_timestamp_ms = 1000;
    client.resend_counter = 5; // Equals MAX_RESEND_COUNT (5)

    // > 5000 ms elapsed
    HAL_GetTick_fake.return_val = 6001;
    framer_get_packet_fake.return_val = false;

    socket_tick(&client);

    // State reset to IDLE and connection dropped
    TEST_ASSERT_EQUAL(SOCKET_IDLE, client.state);
    TEST_ASSERT_EQUAL(SOCKET_DISCONNECTED, client.connection_state);
    TEST_ASSERT_NULL(client.send_callback);

    // Verify send_callback fired with SOCKET_STATUS_TIMEOUT
    TEST_ASSERT_EQUAL(1, spy_send_callback_fake.call_count);
    TEST_ASSERT_EQUAL(SOCKET_STATUS_TIMEOUT, spy_send_callback_fake.arg0_val);
    TEST_ASSERT_EQUAL_PTR((void *)0xABCD, spy_send_callback_fake.arg1_val);

    // Verify connection_callback informed of disconnect
    TEST_ASSERT_EQUAL(1, spy_connection_callback_fake.call_count);
    TEST_ASSERT_FALSE(spy_connection_callback_fake.arg0_val);
    TEST_ASSERT_EQUAL_PTR((void *)0xABCD, spy_connection_callback_fake.arg1_val);
}

void GIVEN_SOCKET_RECEIVING_STATUS_WHEN_elapsed_time_is_exactly_5000ms_THEN_state_stays_RECEIVING_STATUS(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, NULL);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_RECEIVING_STATUS;
    client.last_send_timestamp_ms = 1000;

    // Exactly 5000 ms elapsed -> condition (> 5000) evaluates to false
    HAL_GetTick_fake.return_val = 6000;
    framer_get_packet_fake.return_val = false;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_RECEIVING_STATUS, client.state);
    TEST_ASSERT_EQUAL(0, spy_send_callback_fake.call_count);
    TEST_ASSERT_EQUAL(0, spy_connection_callback_fake.call_count);
}

void GIVEN_SOCKET_RECEIVING_STATUS_and_timeout_exceeded_WHEN_send_callback_is_NULL_THEN_disconnects_safely_without_crash(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, (void *)0xABCD);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_RECEIVING_STATUS;
    client.send_callback = NULL; // Explicitly NULL
    client.last_send_timestamp_ms = 1000;
    client.resend_counter = 5;

    HAL_GetTick_fake.return_val = 6001;
    framer_get_packet_fake.return_val = false;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_IDLE, client.state);
    TEST_ASSERT_EQUAL(SOCKET_DISCONNECTED, client.connection_state);
    TEST_ASSERT_EQUAL(0, spy_send_callback_fake.call_count);

    // Verify connection callback is still notified
    TEST_ASSERT_EQUAL(1, spy_connection_callback_fake.call_count);
    TEST_ASSERT_FALSE(spy_connection_callback_fake.arg0_val);
}

void GIVEN_PROCESSING_STATUS_WHEN_crc_invalid_AND_resend_counter_exceeds_max_THEN_aborts_send_with_TIMEOUT_AND_transitions_to_IDLE(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, (void *)0x1234);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_PROCESSING_STATUS;
    client.send_callback = spy_send_callback;
    client.resend_counter = 6; // > MAX_RESEND_COUNT (5)

    packet_verify_crc_fake.return_val = false;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_IDLE, client.state);
    TEST_ASSERT_NULL(client.send_callback);
    TEST_ASSERT_EQUAL(1, spy_send_callback_fake.call_count);
    TEST_ASSERT_EQUAL(SOCKET_STATUS_TIMEOUT, spy_send_callback_fake.arg0_val);
    TEST_ASSERT_EQUAL_PTR((void *)0x1234, spy_send_callback_fake.arg1_val);
    TEST_ASSERT_EQUAL(0, framer_consume_packet_fake.call_count);
}

void GIVEN_PROCESSING_STATUS_WHEN_server_sends_RESEND_AND_counter_within_limit_THEN_consumes_packet_AND_transitions_to_STARTING_RESEND(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, (void *)0x1234);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_PROCESSING_STATUS;
    client.resend_counter = 2; // <= MAX_RESEND_COUNT

    client.received_packet.type = RESEND;
    packet_verify_crc_fake.return_val = true;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_STARTING_RESEND, client.state);
    TEST_ASSERT_EQUAL(1, framer_consume_packet_fake.call_count);
    TEST_ASSERT_EQUAL(0, spy_send_callback_fake.call_count);
}

void GIVEN_PROCESSING_STATUS_WHEN_server_sends_valid_matching_ACK_THEN_transitions_to_IDLE_AND_send_callback_fired_with_OK(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, (void *)0x5678);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_PROCESSING_STATUS;
    client.send_callback = spy_send_callback;
    client.last_send_sequence_number = 3;

    client.received_packet.type = ACK;
    client.received_packet.sequence_number = 3; // Matches pending send
    packet_verify_crc_fake.return_val = true;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_IDLE, client.state);
    TEST_ASSERT_NULL(client.send_callback);
    TEST_ASSERT_EQUAL(1, spy_send_callback_fake.call_count);
    TEST_ASSERT_EQUAL(SOCKET_STATUS_OK, spy_send_callback_fake.arg0_val);
    TEST_ASSERT_EQUAL_PTR((void *)0x5678, spy_send_callback_fake.arg1_val);
    TEST_ASSERT_EQUAL(1, framer_consume_packet_fake.call_count);
}

void GIVEN_PROCESSING_STATUS_WHEN_server_sends_ACK_with_mismatched_sequence_THEN_consumes_packet_AND_returns_to_RECEIVING_STATUS(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, (void *)0x5678);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_PROCESSING_STATUS;
    client.send_callback = spy_send_callback;
    client.last_send_sequence_number = 3;

    client.received_packet.type = ACK;
    client.received_packet.sequence_number = 2; // Old or unexpected sequence
    packet_verify_crc_fake.return_val = true;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_RECEIVING_STATUS, client.state);
    TEST_ASSERT_EQUAL_PTR(spy_send_callback, client.send_callback);
    TEST_ASSERT_EQUAL(0, spy_send_callback_fake.call_count);
    TEST_ASSERT_EQUAL(1, framer_consume_packet_fake.call_count);
}

void GIVEN_PROCESSING_STATUS_WHEN_server_sends_unrecognized_packet_type_THEN_consumes_packet_AND_returns_to_RECEIVING_STATUS(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, NULL);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_PROCESSING_STATUS;

    client.received_packet.type = CMD; // Neither ACK, RESEND, nor DATA
    packet_verify_crc_fake.return_val = true;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_RECEIVING_STATUS, client.state);
    TEST_ASSERT_EQUAL(1, framer_consume_packet_fake.call_count);
}

void GIVEN_PROCESSING_STATUS_WHEN_server_sends_old_DATA_packet_THEN_re_acks_AND_schedules_STARTING_RESEND(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, NULL);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_PROCESSING_STATUS;
    client.last_received_sequence_number = 5;

    // Server stuck on old sequence
    client.received_packet.type = DATA;
    client.received_packet.sequence_number = 5;
    packet_verify_crc_fake.return_val = true;
    esp32_send_binary_async_fake.return_val = ESP32_TASK_STARTED;

    socket_tick(&client);

    // Verify ACK sent for sequence 5 and on_status_send set to SOCKET_STARTING_RESEND
    TEST_ASSERT_EQUAL(1, packet_create_status_fake.call_count);
    TEST_ASSERT_EQUAL(ACK, packet_create_status_fake.arg1_val);
    TEST_ASSERT_EQUAL(5, packet_create_status_fake.arg2_val);
    TEST_ASSERT_EQUAL(SOCKET_SENDING, client.state);
    TEST_ASSERT_EQUAL(SOCKET_STARTING_RESEND, client.on_status_send);
    TEST_ASSERT_EQUAL(1, framer_consume_packet_fake.call_count);
}

static uint8_t new_rx_payload[] = "server_reply";

void GIVEN_PROCESSING_STATUS_WHEN_server_sends_new_DATA_packet_THEN_acks_AND_fires_both_callbacks(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, (void *)0x9999);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_PROCESSING_STATUS;
    client.send_callback = spy_send_callback;
    client.last_received_sequence_number = 5;

    // Server implicitly acknowledged prior send by answering with new DATA
    client.received_packet.type = DATA;
    client.received_packet.sequence_number = 6;
    client.received_packet.data = new_rx_payload;
    client.received_packet.length = sizeof(new_rx_payload);
    packet_verify_crc_fake.return_val = true;
    esp32_send_binary_async_fake.return_val = ESP32_TASK_STARTED;

    socket_tick(&client);

    // Verify ACK sent for sequence 6 and target return state is SOCKET_IDLE
    TEST_ASSERT_EQUAL(1, packet_create_status_fake.call_count);
    TEST_ASSERT_EQUAL(ACK, packet_create_status_fake.arg1_val);
    TEST_ASSERT_EQUAL(6, packet_create_status_fake.arg2_val);
    TEST_ASSERT_EQUAL(SOCKET_SENDING, client.state);
    TEST_ASSERT_EQUAL(SOCKET_IDLE, client.on_status_send);
    TEST_ASSERT_EQUAL(6, client.last_received_sequence_number);

    // Pending send completed successfully
    TEST_ASSERT_EQUAL(1, spy_send_callback_fake.call_count);
    TEST_ASSERT_EQUAL(SOCKET_STATUS_OK, spy_send_callback_fake.arg0_val);
    TEST_ASSERT_EQUAL_PTR((void *)0x9999, spy_send_callback_fake.arg1_val);
    TEST_ASSERT_NULL(client.send_callback);

    // Incoming data callback notified
    TEST_ASSERT_EQUAL(1, spy_data_callback_fake.call_count);
    TEST_ASSERT_EQUAL(SOCKET_STATUS_OK, spy_data_callback_fake.arg0_val);
    TEST_ASSERT_EQUAL_PTR(new_rx_payload, spy_data_callback_fake.arg1_val);
    TEST_ASSERT_EQUAL(sizeof(new_rx_payload), spy_data_callback_fake.arg2_val);
    TEST_ASSERT_EQUAL_PTR((void *)0x9999, spy_data_callback_fake.arg3_val);

    TEST_ASSERT_EQUAL(1, framer_consume_packet_fake.call_count);
}

void GIVEN_PROCESSING_STATUS_WHEN_crc_invalid_AND_resend_counter_within_limit_THEN_consumes_packet_AND_transitions_to_STARTING_RESEND(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, (void *)0x1234);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_PROCESSING_STATUS;
    client.send_callback = spy_send_callback;
    client.resend_counter = 2; // <= MAX_RESEND_COUNT (5)

    packet_verify_crc_fake.return_val = false;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_STARTING_RESEND, client.state);
    TEST_ASSERT_EQUAL(1, framer_consume_packet_fake.call_count);
    TEST_ASSERT_EQUAL(0, spy_send_callback_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(spy_send_callback, client.send_callback);
}

void GIVEN_PROCESSING_STATUS_WHEN_server_sends_RESEND_AND_resend_counter_exceeds_max_THEN_aborts_send_with_TIMEOUT_AND_transitions_to_IDLE(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, (void *)0x1234);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_PROCESSING_STATUS;
    client.send_callback = spy_send_callback;
    client.resend_counter = 6; // > MAX_RESEND_COUNT (5)

    client.received_packet.type = RESEND;
    packet_verify_crc_fake.return_val = true;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_IDLE, client.state);
    TEST_ASSERT_NULL(client.send_callback);
    TEST_ASSERT_EQUAL(1, spy_send_callback_fake.call_count);
    TEST_ASSERT_EQUAL(SOCKET_STATUS_TIMEOUT, spy_send_callback_fake.arg0_val);
    TEST_ASSERT_EQUAL_PTR((void *)0x1234, spy_send_callback_fake.arg1_val);
    TEST_ASSERT_EQUAL(0, framer_consume_packet_fake.call_count);
}

void GIVEN_PROCESSING_STATUS_WHEN_server_sends_DATA_AND_status_send_fails_THEN_packet_not_consumed(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, (void *)0x1234);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_PROCESSING_STATUS;
    client.send_callback = spy_send_callback;
    client.last_received_sequence_number = 5;

    client.received_packet.type = DATA;
    client.received_packet.sequence_number = 6;
    client.received_packet.data = new_rx_payload;
    client.received_packet.length = sizeof(new_rx_payload);

    packet_verify_crc_fake.return_val = true;
    packet_create_status_fake.return_val = false; // Simulation of status packet failure

    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_IDLE, client.state);
    TEST_ASSERT_EQUAL(0, framer_consume_packet_fake.call_count);
    TEST_ASSERT_EQUAL(0, spy_send_callback_fake.call_count);
    TEST_ASSERT_EQUAL(0, spy_data_callback_fake.call_count);
}

void GIVEN_SOCKET_STARTING_RESEND_WHEN_esp_starts_task_THEN_increments_resend_counter_AND_transitions_to_SENDING(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, (void *)0x1234);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_STARTING_RESEND;
    client.send_callback = spy_send_callback;
    client.resend_counter = 1;
    client.send_length = 16;
    memcpy(client.send_buffer, "buffered_payload", 16);

    esp32_send_binary_async_fake.return_val = ESP32_TASK_STARTED;

    socket_tick(&client);

    // Verify counter incremented and transition to SENDING
    TEST_ASSERT_EQUAL(2, client.resend_counter);
    TEST_ASSERT_EQUAL(SOCKET_SENDING, client.state);

    // Verify binary transmission dispatched with cached send buffer
    TEST_ASSERT_EQUAL(1, esp32_send_binary_async_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(&dummy_esp32, esp32_send_binary_async_fake.arg0_val);
    TEST_ASSERT_EQUAL_PTR(client.send_buffer, esp32_send_binary_async_fake.arg1_val);
    TEST_ASSERT_EQUAL(16, esp32_send_binary_async_fake.arg2_val);
    TEST_ASSERT_NOT_NULL(esp32_send_binary_async_fake.arg3_val);
    TEST_ASSERT_EQUAL(5000, esp32_send_binary_async_fake.arg4_val);

    // Callback should not be triggered yet
    TEST_ASSERT_EQUAL(0, spy_send_callback_fake.call_count);
}

void GIVEN_SOCKET_STARTING_RESEND_WHEN_esp_busy_THEN_state_stays_STARTING_RESEND_AND_counter_not_incremented(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, (void *)0x1234);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_STARTING_RESEND;
    client.send_callback = spy_send_callback;
    client.resend_counter = 2;
    client.send_length = 8;

    esp32_send_binary_async_fake.return_val = ESP32_TASK_BUSY;

    socket_tick(&client);

    // State and retry count preserved so tick can retry next cycle
    TEST_ASSERT_EQUAL(SOCKET_STARTING_RESEND, client.state);
    TEST_ASSERT_EQUAL(2, client.resend_counter);
    TEST_ASSERT_EQUAL(1, esp32_send_binary_async_fake.call_count);
    TEST_ASSERT_EQUAL(0, spy_send_callback_fake.call_count);
}

void GIVEN_SOCKET_STARTING_RESEND_WHEN_esp_rejects_send_THEN_aborts_with_ERROR_AND_transitions_to_IDLE(void)
{
    socket_init(&client, &dummy_esp32, spy_connection_callback, spy_data_callback, (void *)0xABCD);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_STARTING_RESEND;
    client.send_callback = spy_send_callback;
    client.resend_counter = 1;
    client.send_length = 8;

    esp32_send_binary_async_fake.return_val = ESP32_TASK_REJECTED;

    socket_tick(&client);

    // Aborts active send task cleanly
    TEST_ASSERT_EQUAL(SOCKET_IDLE, client.state);
    TEST_ASSERT_NULL(client.send_callback);

    TEST_ASSERT_EQUAL(1, spy_send_callback_fake.call_count);
    TEST_ASSERT_EQUAL(SOCKET_STATUS_ERROR, spy_send_callback_fake.arg0_val);
    TEST_ASSERT_EQUAL_PTR((void *)0xABCD, spy_send_callback_fake.arg1_val);
}

int main() {
    UNITY_BEGIN();

    printf("[socket_init()]-------------------------------------\n");
    RUN_TEST(GIVEN_NULL_ptrs_WHEN_socket_init_called_THEN_false_returned);
    RUN_TEST(GIVEN_framer_init_fails_WHEN_socket_init_called_THEN_false_returned);
    RUN_TEST(WHEN_socket_init_called_THEN_true_returned_AND_fields_set_correctly);
    printf("\n");

    printf("[socket_connect()]----------------------------------\n");
    RUN_TEST(GIVEN_NULL_ptrs_WHEN_socket_connect_called_THEN_SOCKET_TASK_REJECTED_returned);
    RUN_TEST(GIVEN_client_in_invalid_state_WHEN_socket_connect_called_THEN_SOCKET_TASK_BUSY_returned);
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
    RUN_TEST(GIVEN_SOCKET_DISCONNECTING_state_WHEN_on_disconnect_response_invoked_with_error_THEN_connection_state_preserved);
    RUN_TEST(GIVEN_socket_is_connected_called_WHEN_various_states_provided_THEN_expected_boolean_returned);
    printf("\n");

    printf("[socket_disconnect()]-------------------------------\n");
    RUN_TEST(GIVEN_NULL_ptr_WHEN_socket_disconnect_called_THEN_SOCKET_TASK_REJECTED_returned);
    RUN_TEST(GIVEN_client_in_invalid_state_WHEN_socket_disconnect_called_THEN_SOCKET_TASK_BUSY_returned);
    RUN_TEST(GIVEN_client_already_disconnected_WHEN_socket_disconnect_called_THEN_SOCKET_TASK_REJECTED_returned);
    RUN_TEST(GIVEN_SOCKET_CONNECTED_state_WHEN_socket_disconnect_called_AND_scheduled_command_send_THEN_SOCKET_TASK_STARTED_returned_AND_connection_state_set_to_SOCKET_DISCONNECTING_SEND);
    RUN_TEST(WHEN_socket_disconnect_called_AND_esp_busy_THEN_SOCKET_TASK_BUSY_returned_AND_connection_state_stays_the_same);
    RUN_TEST(WHEN_socket_disconnect_called_AND_esp_rejected_send_THEN_SOCKET_TASK_REJECTED_returned_AND_connection_state_stays_the_same);
    RUN_TEST(GIVEN_SOCKET_DISCONNECTING_state_WHEN_on_disconnect_response_invoked_THEN_transitions_to_DISCONNECTED_AND_connection_callback_fired);
    printf("\n");

    printf("[socket_send()]-------------------------------------\n");
    RUN_TEST(GIVEN_invalid_arguments_WHEN_socket_send_called_THEN_SOCKET_TASK_REJECTED_returned);
    RUN_TEST(GIVEN_client_not_connected_WHEN_socket_send_called_THEN_SOCKET_TASK_REJECTED_returned);
    RUN_TEST(GIVEN_client_not_in_IDLE_state_WHEN_socket_send_called_THEN_SOCKET_TASK_BUSY_returned);
    RUN_TEST(GIVEN_packet_serialization_fails_WHEN_socket_send_called_THEN_SOCKET_TASK_REJECTED_returned);
    RUN_TEST(GIVEN_valid_state_WHEN_socket_send_called_AND_esp_starts_task_THEN_transitions_to_SENDING_AND_fields_updated);
    RUN_TEST(GIVEN_valid_state_WHEN_socket_send_called_AND_esp_busy_THEN_SOCKET_TASK_BUSY_returned);
    RUN_TEST(GIVEN_valid_state_WHEN_socket_send_called_AND_esp_rejected_THEN_SOCKET_TASK_REJECTED_returned);
    RUN_TEST(GIVEN_SOCKET_SENDING_state_WHEN_on_send_invoked_with_OK_THEN_transitions_to_RECEIVING_STATUS_AND_timestamp_recorded);
    RUN_TEST(GIVEN_SOCKET_SENDING_state_WHEN_on_send_invoked_with_TIMEOUT_THEN_resets_to_IDLE_AND_send_callback_fired_with_TIMEOUT);
    RUN_TEST(GIVEN_SOCKET_SENDING_state_WHEN_on_send_invoked_with_ERROR_THEN_resets_to_IDLE_AND_send_callback_fired_with_ERROR);
    RUN_TEST(GIVEN_SOCKET_SENDING_state_WHEN_on_send_invoked_with_OVERFLOW_THEN_resets_to_IDLE_AND_send_callback_fired_with_OVERFLOW);
    printf("\n");

    printf("[socket_tick() ------------------------------\n");
    printf("Handling SOCKET_IDLE state\n");
    RUN_TEST(GIVEN_NULL_client_WHEN_socket_tick_called_THEN_returns_safely);
    RUN_TEST(GIVEN_client_disconnected_WHEN_socket_tick_called_THEN_only_esp32_tick_invoked);
    RUN_TEST(GIVEN_ipd_callback_invoked_WHEN_bytes_received_THEN_fed_into_framer);
    RUN_TEST(GIVEN_SOCKET_IDLE_and_no_packet_in_framer_WHEN_socket_tick_called_THEN_state_stays_IDLE);
    RUN_TEST(GIVEN_SOCKET_IDLE_and_DATA_packet_available_WHEN_socket_tick_called_THEN_transitions_to_PROCESSING_RECEIVED_PACKET);
    RUN_TEST(GIVEN_SOCKET_IDLE_and_non_DATA_packet_available_WHEN_socket_tick_called_THEN_packet_consumed_AND_state_stays_IDLE);
    
    printf("Handling SOCKET_PROCESSING_RECEIVED_PACKET state\n");
    RUN_TEST(GIVEN_PROCESSING_RECEIVED_PACKET_WHEN_crc_invalid_THEN_sends_RESEND_AND_consumes_packet);
    RUN_TEST(GIVEN_PROCESSING_RECEIVED_PACKET_WHEN_type_is_not_DATA_THEN_consumes_packet_AND_transitions_to_IDLE);
    RUN_TEST(GIVEN_PROCESSING_RECEIVED_PACKET_WHEN_duplicate_sequence_number_THEN_re_acks_AND_consumes_packet_WITHOUT_data_callback);
    RUN_TEST(GIVEN_PROCESSING_RECEIVED_PACKET_WHEN_new_packet_received_THEN_sends_ACK_AND_invokes_data_callback);
    RUN_TEST(GIVEN_PROCESSING_RECEIVED_PACKET_WHEN_packet_create_status_fails_THEN_transitions_to_IDLE_AND_packet_not_consumed);
    RUN_TEST(GIVEN_PROCESSING_RECEIVED_PACKET_WHEN_packet_to_bytes_fails_THEN_transitions_to_IDLE_AND_packet_not_consumed);
    RUN_TEST(GIVEN_PROCESSING_RECEIVED_PACKET_WHEN_status_send_rejected_THEN_transitions_to_IDLE_AND_packet_not_consumed);
    RUN_TEST(GIVEN_status_packet_sending_WHEN_on_send_status_packet_called_with_OK_THEN_transitions_to_on_status_send_state);
    RUN_TEST(GIVEN_status_packet_sending_WHEN_on_send_status_packet_called_with_ERROR_THEN_transitions_to_IDLE);

    printf("Handling SOCKET_SENDING state\n");
    RUN_TEST(GIVEN_SOCKET_SENDING_state_WHEN_socket_tick_called_THEN_waits_for_completion_AND_state_unchanged);

    printf("Handling SOCKET_RECEIVING_STATUS state\n");
    RUN_TEST(GIVEN_SOCKET_RECEIVING_STATUS_and_packet_available_WHEN_socket_tick_called_THEN_transitions_to_PROCESSING_STATUS);
    RUN_TEST(GIVEN_SOCKET_RECEIVING_STATUS_and_no_packet_WHEN_within_timeout_THEN_state_stays_RECEIVING_STATUS);
    RUN_TEST(GIVEN_SOCKET_RECEIVING_STATUS_and_timeout_exceeded_WHEN_resend_counter_below_max_THEN_transitions_to_STARTING_RESEND);
    RUN_TEST(GIVEN_SOCKET_RECEIVING_STATUS_and_timeout_exceeded_WHEN_resend_counter_reaches_max_THEN_aborts_send_AND_disconnects);
    RUN_TEST(GIVEN_SOCKET_RECEIVING_STATUS_WHEN_elapsed_time_is_exactly_5000ms_THEN_state_stays_RECEIVING_STATUS);
    RUN_TEST(GIVEN_SOCKET_RECEIVING_STATUS_and_timeout_exceeded_WHEN_send_callback_is_NULL_THEN_disconnects_safely_without_crash);

    printf("Handling SOCKET_PROCESSING_STATUS state\n");
    RUN_TEST(GIVEN_PROCESSING_STATUS_WHEN_crc_invalid_AND_resend_counter_exceeds_max_THEN_aborts_send_with_TIMEOUT_AND_transitions_to_IDLE);
    RUN_TEST(GIVEN_PROCESSING_STATUS_WHEN_server_sends_RESEND_AND_counter_within_limit_THEN_consumes_packet_AND_transitions_to_STARTING_RESEND);
    RUN_TEST(GIVEN_PROCESSING_STATUS_WHEN_server_sends_valid_matching_ACK_THEN_transitions_to_IDLE_AND_send_callback_fired_with_OK);
    RUN_TEST(GIVEN_PROCESSING_STATUS_WHEN_server_sends_ACK_with_mismatched_sequence_THEN_consumes_packet_AND_returns_to_RECEIVING_STATUS);
    RUN_TEST(GIVEN_PROCESSING_STATUS_WHEN_server_sends_unrecognized_packet_type_THEN_consumes_packet_AND_returns_to_RECEIVING_STATUS);
    RUN_TEST(GIVEN_PROCESSING_STATUS_WHEN_server_sends_old_DATA_packet_THEN_re_acks_AND_schedules_STARTING_RESEND);
    RUN_TEST(GIVEN_PROCESSING_STATUS_WHEN_server_sends_new_DATA_packet_THEN_acks_AND_fires_both_callbacks);
    RUN_TEST(GIVEN_PROCESSING_STATUS_WHEN_crc_invalid_AND_resend_counter_within_limit_THEN_consumes_packet_AND_transitions_to_STARTING_RESEND);
    RUN_TEST(GIVEN_PROCESSING_STATUS_WHEN_server_sends_RESEND_AND_resend_counter_exceeds_max_THEN_aborts_send_with_TIMEOUT_AND_transitions_to_IDLE);
    RUN_TEST(GIVEN_PROCESSING_STATUS_WHEN_server_sends_DATA_AND_status_send_fails_THEN_packet_not_consumed);

    printf("Handling SOCKET_STARTING_RESEND state\n");
    RUN_TEST(GIVEN_SOCKET_STARTING_RESEND_WHEN_esp_starts_task_THEN_increments_resend_counter_AND_transitions_to_SENDING);
    RUN_TEST(GIVEN_SOCKET_STARTING_RESEND_WHEN_esp_busy_THEN_state_stays_STARTING_RESEND_AND_counter_not_incremented);
    RUN_TEST(GIVEN_SOCKET_STARTING_RESEND_WHEN_esp_rejects_send_THEN_aborts_with_ERROR_AND_transitions_to_IDLE);

    return UNITY_END();
}

