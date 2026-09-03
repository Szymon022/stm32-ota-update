#include "crc.h"
#include "esp32.h"
#include "packet_defs.h"
#include "socket_client.h"
#include "unity.h"
#include "fff.h"
#include "unity_internals.h"

DEFINE_FFF_GLOBALS;

// esp mocks
FAKE_VALUE_FUNC(bool, esp32_init, Esp32 *, SerialModem *);
FAKE_VOID_FUNC(esp32_tick, Esp32 *);
FAKE_VALUE_FUNC(Esp32TaskStatus, esp32_send_at_command, Esp32 *, uint8_t *, uint16_t);
FAKE_VALUE_FUNC(Esp32TaskStatus, esp32_send_binary, Esp32 *, uint8_t *, uint16_t);
FAKE_VALUE_FUNC(bool, esp32_is_send_complete, const Esp32 *, Esp32SendStatus *);
FAKE_VALUE_FUNC(bool, esp32_is_response_ready, const Esp32 *, Esp32ResponseStatus *);
FAKE_VALUE_FUNC(Esp32TaskStatus, esp32_receive_at_response, Esp32 *);
FAKE_VALUE_FUNC(Esp32TaskStatus, esp32_receive_bin_response, Esp32 *);
FAKE_VALUE_FUNC(bool, esp32_get_response, Esp32 *, uint8_t **, uint16_t *);

// packet mocks
FAKE_VALUE_FUNC(bool, packet_create_data, Packet *, uint8_t *, uint16_t , uint8_t);
FAKE_VALUE_FUNC(bool, packet_create_status, Packet *, PacketType, uint8_t);
FAKE_VALUE_FUNC(bool, packet_from_bytes, uint8_t *, const uint16_t, Packet *);
FAKE_VALUE_FUNC(bool, packet_to_bytes, const Packet *, uint8_t *, uint16_t, uint16_t *);
FAKE_VALUE_FUNC(bool, packet_get_type, const Packet *, PacketType *); 
FAKE_VALUE_FUNC(bool, packet_verify_crc, const Packet *);
FAKE_VALUE_FUNC(uint16_t, packet_get_size, const Packet *);

SocketClient client;
Esp32 esp32;

void setUp() {
    socket_init(&client, &esp32);

    RESET_FAKE(esp32_init);
    RESET_FAKE(esp32_tick);
    RESET_FAKE(esp32_send_at_command);
    RESET_FAKE(esp32_send_binary);
    RESET_FAKE(esp32_is_send_complete);
    RESET_FAKE(esp32_is_response_ready);
    RESET_FAKE(esp32_receive_at_response);
    RESET_FAKE(esp32_receive_bin_response);
    RESET_FAKE(esp32_get_response);

    RESET_FAKE(packet_create_data);
    RESET_FAKE(packet_create_status);
    RESET_FAKE(packet_from_bytes);
    RESET_FAKE(packet_to_bytes);
    RESET_FAKE(packet_get_type);
    RESET_FAKE(packet_verify_crc);
    RESET_FAKE(packet_get_size);
}

void tearDown() {
}

// socket_init()
void GIVEN_NULL_ptrs_WHEN_socket_init_called_THEN_false_returned();
void WHEN_socket_init_called_THEN_true_returned_AND_fields_set_correctly();

// socket_connect()
void GIVEN_NULL_ptrs_WHEN_socket_connect_called_THEN_SOCKET_TASK_REJECTED_returned();
void GIVEN_client_in_invalid_state_WHEN_socket_connect_called_THEN_SOCKET_TASK_REJECTED_returned();
void GIVEN_client_already_connected_WHEN_socket_connect_called_THEN_SOCKET_TASK_REJECTED_returned();
void WHEN_socket_connect_called_THEN_send_command_set_properly();
void WHEN_socket_connect_called_AND_scheduled_command_send_THEN_SOCKET_TASK_STARTED_returned_AND_connection_state_set_to_SOCKET_CONNECTING_SEND();
void WHEN_socket_connect_called_AND_esp_busy_THEN_SOCKET_TASK_BUSY_returned_AND_connection_state_stays_the_same();
void WHEN_socket_connect_called_AND_esp_rejected_send_THEN_SOCKET_TASK_REJECTED_returned_AND_connection_state_stays_the_same();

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

    // socket_init()
    RUN_TEST(GIVEN_NULL_ptrs_WHEN_socket_init_called_THEN_false_returned);
    RUN_TEST(WHEN_socket_init_called_THEN_true_returned_AND_fields_set_correctly);
    
    // socket_connect()
    RUN_TEST(GIVEN_NULL_ptrs_WHEN_socket_connect_called_THEN_SOCKET_TASK_REJECTED_returned);
    RUN_TEST(GIVEN_client_in_invalid_state_WHEN_socket_connect_called_THEN_SOCKET_TASK_REJECTED_returned);
    RUN_TEST(GIVEN_client_already_connected_WHEN_socket_connect_called_THEN_SOCKET_TASK_REJECTED_returned);
    RUN_TEST(WHEN_socket_connect_called_THEN_send_command_set_properly);
    RUN_TEST(WHEN_socket_connect_called_AND_scheduled_command_send_THEN_SOCKET_TASK_STARTED_returned_AND_connection_state_set_to_SOCKET_CONNECTING_SEND);
    RUN_TEST(WHEN_socket_connect_called_AND_esp_busy_THEN_SOCKET_TASK_BUSY_returned_AND_connection_state_stays_the_same);
    RUN_TEST(WHEN_socket_connect_called_AND_esp_rejected_send_THEN_SOCKET_TASK_REJECTED_returned_AND_connection_state_stays_the_same);
    
    // socket_disconnect()
    RUN_TEST(GIVEN_NULL_ptr_WHEN_socket_disconnect_called_THEN_SOCKET_TASK_REJECTED_returned);
    RUN_TEST(GIVEN_client_in_invalid_state_WHEN_socket_disconnect_called_THEN_SOCKET_TASK_REJECTED_returned);
    RUN_TEST(GIVEN_client_already_disconnected_WHEN_socket_disconnect_called_THEN_SOCKET_TASK_REJECTED_returned);
    RUN_TEST(GIVEN_SOCKET_CONNECTED_state_WHEN_socket_disconnect_called_AND_scheduled_command_send_THEN_SOCKET_TASK_STARTED_returned_AND_connection_state_set_to_SOCKET_DISCONNECTING_SEND);
    RUN_TEST(WHEN_socket_disconnect_called_AND_esp_busy_THEN_SOCKET_TASK_BUSY_returned_AND_connection_state_stays_the_same);
    RUN_TEST(WHEN_socket_disconnect_called_AND_esp_rejected_send_THEN_SOCKET_TASK_REJECTED_returned_AND_connection_state_stays_the_same);

    // socket_is_connected()
    RUN_TEST(GIVEN_NULL_ptr_WHEN_socket_is_connected_called_THEN_false_returned);
    RUN_TEST(GIVEN_client_in_SOCKET_CONNECTED_state_WHEN_socket_is_connected_called_THEN_true_returned);
    RUN_TEST(GIVEN_client_in_other_than_SOCKET_CONNECTED_state_WHEN_socket_is_connected_called_THEN_false_returned);

    // socket_tick()
    // SOCKET_DISCONNECTED
    RUN_TEST(GIVEN_SOCKET_DISCONNECTED_state_WHEN_socket_tick_called_THEN_state_stays_the_same);

    // SOCKET_CONNECTING_SEND
    RUN_TEST(GIVEN_SOCKET_CONNECTING_SEND_state_WHEN_socket_tick_called_AND_esp_send_not_completed_THEN_connection_state_stays_the_same);
    RUN_TEST(GIVEN_SOCKET_CONNECTING_SEND_state_WHEN_socket_tick_called_AND_esp_send_returned_not_ok_status_THEN_connection_state_transtions_to_SOCKET_DISCONNECTED);
    RUN_TEST(GIVEN_SOCKET_CONNECTING_SEND_state_WHEN_socket_tick_called_AND_esp_receive_started_THEN_connection_state_transtions_to_SOCKET_CONNECTING_RECEIVE);
    RUN_TEST(GIVEN_SOCKET_CONNECTING_SEND_state_WHEN_socket_tick_called_AND_esp_receive_busy_THEN_connection_state_stays_the_same);
    RUN_TEST(GIVEN_SOCKET_CONNECTING_SEND_state_WHEN_socket_tick_called_AND_esp_receive_rejected_THEN_connection_state_transitions_to_SOCKET_DISCONNECTED);

    // SOCKET_CONNECTING_RECEIVE
    RUN_TEST(GIVEN_SOCKET_CONNECTING_RECEIVE_state_WHEN_socket_tick_called_AND_esp_response_not_ready_THEN_connection_state_stays_the_same);
    RUN_TEST(GIVEN_SOCKET_CONNECTION_RECEIVE_state_WHEN_socket_tick_called_AND_esp_response_ready_AND_not_ok_THEN_connection_state_transtions_to_SOCKET_DISCONNECTED);
    RUN_TEST(GIVEN_SOCKET_CONNECTION_RECEIVE_state_WHEN_socket_tick_called_AND_esp_response_ready_AND_ok_THEN_sequence_numbers_are_reset_AND_connection_state_transtions_to_SOCKET_CONNECTED);

    // SOCKET_DISCONNECTING_SEND
    RUN_TEST(GIVEN_SOCKET_DISCONNECTING_SEND_state_WHEN_socket_tick_called_AND_esp_send_not_completed_THEN_connection_state_stays_the_same);
    RUN_TEST(GIVEN_SOCKET_DISCONNECTING_SEND_state_WHEN_socket_tick_called_AND_esp_send_returned_not_ok_status_THEN_connection_state_transtions_to_SOCKET_CONNECTED);
    RUN_TEST(GIVEN_SOCKET_DISCONNECTING_SEND_state_WHEN_socket_tick_called_AND_esp_receive_started_THEN_connection_state_transtions_to_SOCKET_DISCONNECTING_RECEIVE);
    RUN_TEST(GIVEN_SOCKET_DISCONNECTION_SEND_state_WHEN_socket_tick_called_AND_esp_receive_busy_THEN_connection_state_stays_the_same);
    RUN_TEST(GIVEN_SOCKET_DISCONNECTION_SEND_state_WHEN_socket_tick_called_AND_esp_receive_rejected_THEN_connection_state_transitions_to_SOCKET_CONNECTED);

    // SOCKET_DISCONNECTING_RECEIVE
    RUN_TEST(GIVEN_SOCKET_DISCONNECTING_RECEIVE_state_WHEN_socket_tick_called_AND_esp_response_not_ready_THEN_connection_state_stays_the_same);
    RUN_TEST(GIVEN_SOCKET_DISCONNECTING_RECEIVE_state_WHEN_socket_tick_called_AND_esp_response_ready_AND_not_ok_THEN_connection_state_transtions_to_SOCKET_CONNECTED);
    RUN_TEST(GIVEN_SOCKET_DISCONNECTING_RECEIVE_state_WHEN_socket_tick_called_AND_esp_response_ready_AND_ok_THEN_sequence_numbers_are_reset_AND_connection_state_transtions_to_SOCKET_DISCONNECTED);

    // SOCKET_CONNECTED
    // SOCKET_SENDING
    RUN_TEST(GIVEN_SOCKET_SENDING_state_WHEN_socket_tick_called_AND_esp_send_not_complete_THEN_state_stays_the_same);
    RUN_TEST(GIVEN_SOCKET_SENDING_state_WHEN_socket_tick_called_AND_esp_send_status_not_ok_THEN_state_transitions_to_SOCKET_IDLE);
    RUN_TEST(GIVEN_SOCKET_SENDING_state_WHEN_socket_tick_called_AND_esp_send_status_ok_AND_esp_receive_started_THEN_transitions_to_SOCKET_RECEIVING_STATUS);
    RUN_TEST(GIVEN_SOCKET_SENDING_state_WHEN_socket_tick_called_AND_esp_send_status_ok_AND_esp_receive_busy_THEN_state_stays_the_same);
    RUN_TEST(GIVEN_SOCKET_SENDING_state_WHEN_socket_tick_called_AND_esp_send_status_ok_AND_esp_receive_rejected_THEN_state_transtions_to_SOCKET_IDLE);

    // SOCKET_RECEIVING_STATUS
    RUN_TEST(GIVEN_SOCKET_RECEIVING_STATUS_state_WHEN_socket_tick_called_AND_esp_response_not_ready_THEN_state_stays_the_same);
    RUN_TEST(GIVEN_SOCKET_RECEIVING_STATUS_state_WHEN_socket_tick_called_AND_esp_response_not_ok_THEN_state_transitions_to_SOCKET_IDLE);
    RUN_TEST(GIVEN_SOCKET_RECEIVING_STATUS_state_WHEN_socket_tick_called_AND_esp_response_ok_AND_received_valid_packet_THEN_state_transtions_to_SOCKET_PROCESSING_STATUS);
    RUN_TEST(GIVEN_SOCKET_RECEIVING_STATUS_state_WHEN_socket_tick_called_AND_esp_response_ok_AND_received_invalid_packet_THEN_state_transitions_to_SOCKET_IDLE);

    // SOCKET_PROCESSING_STATUS
    RUN_TEST(GIVEN_SOCKET_PROCESSING_STATUS_state_AND_resend_counter_below_limit_WHEN_socket_tick_called_AND_crc_is_valid_AND_packet_type_RESEND_THEN_schedules_resend_of_last_send_packet_AND_transitions_to_SOCKET_SENDING_STATE_and_increments_resend_counter);
    RUN_TEST(GIVEN_SOCKET_PROCESSING_STATUS_state_AND_resend_counter_below_limit_WHEN_socket_tick_called_AND_crc_is_valid_AND_packet_type_RESEND_AND_esp_busy_THEN_state_stays_the_same_AND_resend_counter_not_incremented);
    RUN_TEST(GIVEN_SOCKET_PROCESSING_STATUS_state_AND_resend_counter_below_limit_WHEN_socket_tick_called_AND_crc_is_valid_AND_packet_type_RESEND_AND_esp_rejected_send_THEN_state_transtions_to_SOCKET_IDLE_AND_resend_counter_not_incremented);
    RUN_TEST(GIVEN_SOCKET_PROCESSING_STATUS_state_AND_resend_counter_hit_limit_WHEN_socket_tick_called_AND_crc_is_valid_AND_packet_type_RESEND_THEN_state_transtions_to_SOCKET_IDLE_AND_resend_counter_not_incremented);

    RUN_TEST(GIVEN_SOCKET_PROCESSING_STATUS_state_AND_resend_counter_below_limit_WHEN_socket_tick_called_AND_crc_is_invalid_THEN_schedules_resend_of_last_send_packet_AND_transitions_to_SOCKET_SENDING_STATE_and_increments_resend_counter);
    RUN_TEST(GIVEN_SOCKET_PROCESSING_STATUS_state_AND_resend_counter_below_limit_WHEN_socket_tick_called_AND_crc_is_invalid_AND_esp_busy_THEN_state_stays_the_same_AND_resend_counter_not_incremented);
    RUN_TEST(GIVEN_SOCKET_PROCESSING_STATUS_state_AND_resend_counter_below_limit_WHEN_socket_tick_called_AND_crc_is_invalid_AND_esp_rejected_send_THEN_state_transtions_to_SOCKET_IDLE_AND_resend_counter_not_incremented);
    RUN_TEST(GIVEN_SOCKET_PROCESSING_STATUS_state_AND_resend_counter_hit_limit_WHEN_socket_tick_called_AND_crc_is_invalid_THEN_state_transtions_to_SOCKET_IDLE_AND_resend_counter_not_incremented);

    RUN_TEST(GIVEN_SOCKET_PROCESSING_STATUS_state_WHEN_socket_tick_called_AND_crc_is_valid_AND_packet_is_not_ACK_THEN_state_transitions_to_SOCKET_RECEIVE_STATUS);
    RUN_TEST(GIVEN_SOCKET_PROCESSING_STATUS_state_WHEN_socket_tick_called_AND_crc_is_valid_AND_packet_is_ACK_AND_packet_sequence_number_matches_client_sequence_number_THEN_state_transitions_to_SOCKET_IDLE_AND_sequence_number_not_incremented);
    RUN_TEST(GIVEN_SOCKET_PROCESSING_STATUS_state_WHEN_socket_tick_called_AND_crc_is_valid_AND_packet_is_ACK_AND_packet_sequence_number_does_not_match_client_sequence_number_THEN_state_transitions_to_SOCKET_RECEIVING_STATUS_AND_sequence_number_not_incremented);

    // SOCKET_RECEIVEING
    RUN_TEST(GIVEN_SOCKET_RECEIVING_state_WHEN_socket_tick_called_AND_esp_response_not_ready_THEN_state_stays_the_same);
    RUN_TEST(GIVEN_SOCKET_RECEIVING_state_WHEN_socket_tick_called_AND_esp_response_not_ok_THEN_state_transitions_to_SOCKET_IDLE);
    RUN_TEST(GIVEN_SOCKET_RECEIVING_state_WHEN_socket_tick_called_AND_esp_response_ok_AND_failed_to_parse_packet_THEN_state_transitions_to_SOCKET_IDLE);
    RUN_TEST(GIVEN_SOCKET_RECEIVING_state_WHEN_socket_tick_called_AND_esp_response_ok_THEN_state_transitions_to_SOCKET_PROCESSING_RECEIVED_PACKET_AND_sets_received_packet);

    // SOCKET_PROCESSING_RECEIVED_PACKET
    RUN_TEST(GIVEN_SOCKET_PROCESSING_RECEIVED_PACKET_state_WHEN_socket_tick_called_AND_crc_invalid_AND_esp_send_busy_THEN_state_stays_the_same);
    RUN_TEST(GIVEN_SOCKET_PROCESSING_RECEIVED_PACKET_state_WHEN_socket_tick_called_AND_crc_invalid_AND_esp_send_rejected_THEN_state_transitions_to_SOCKET_IDLE);
    RUN_TEST(GIVEN_SOCKET_PROCESSING_RECEIVED_PACKET_state_WHEN_socket_tick_called_AND_crc_invalid_AND_esp_send_started_THEN_state_transitions_to_SOCKET_RECEIVING);
    RUN_TEST(GIVEN_SOCKET_PROCESSING_RECEIVED_PACKET_state_WHEN_socket_tick_called_AND_received_packet_not_DATA_THEN_state_transitions_to_SOCKET_RECEIVING);
    RUN_TEST(GIVEN_SOCKET_PROCESSING_RECEIVED_PACKET_state_WHEN_socket_tick_called_AND_client_last_received_sequence_number_matches_packet_sequence_number_AND_esp_send_scheduled_THEN_state_transitions_to_SOCKET_RECEIVING);
    RUN_TEST(GIVEN_SOCKET_PROCESSING_RECEIVED_PACKET_state_WHEN_socket_tick_called_AND_client_last_received_sequence_number_matches_packet_sequence_number_AND_esp_send_busy_THEN_state_stays_the_same);
    RUN_TEST(GIVEN_SOCKET_PROCESSING_RECEIVED_PACKET_state_WHEN_socket_tick_called_AND_client_last_received_sequence_number_matches_packet_sequence_number_AND_esp_send_rejected_THEN_state_transitions_to_SOCKET_IDLE);
    RUN_TEST(GIVEN_SOCKET_PROCESSING_RECEIVED_PACKET_state_WHEN_socket_tick_called_AND_client_last_received_sequence_number_does_not_match_packet_sequence_number_AND_esp_send_scheduled_THEN_state_transitions_to_SOCKET_IDLE);
    RUN_TEST(GIVEN_SOCKET_PROCESSING_RECEIVED_PACKET_state_WHEN_socket_tick_called_AND_client_last_received_sequence_number_does_not_match_packet_sequence_number_AND_esp_send_busy_THEN_state_stays_the_same);
    RUN_TEST(GIVEN_SOCKET_PROCESSING_RECEIVED_PACKET_state_WHEN_socket_tick_called_AND_client_last_received_sequence_number_does_not_match_packet_sequence_number_AND_esp_send_rejected_THEN_state_transitions_to_SOCKET_IDLE);

    return UNITY_END();
}

// socket_init()
void GIVEN_NULL_ptrs_WHEN_socket_init_called_THEN_false_returned()
{
    Esp32 esp;
    SocketClient client;
    TEST_ASSERT_FALSE(socket_init(NULL, NULL));
    TEST_ASSERT_FALSE(socket_init(NULL, &esp));

    TEST_ASSERT_FALSE(socket_init(&client, NULL));
}

void WHEN_socket_init_called_THEN_true_returned_AND_fields_set_correctly()
{
    Esp32 esp;
    SocketClient client;

    TEST_ASSERT_TRUE(socket_init(&client, &esp));

    TEST_ASSERT_EQUAL_PTR(&esp, client.esp32);

    TEST_ASSERT_EQUAL(0, client.resend_counter);
    TEST_ASSERT_EQUAL_INT16(-1, client.last_received_sequence_number);
    TEST_ASSERT_EQUAL_INT16(-1, client.last_send_sequence_number);
    TEST_ASSERT_EQUAL_UINT8(0, client.sequence_number);

    TEST_ASSERT_EQUAL_UINT16(0, client.send_length);

    Packet packet;
    memset(&packet, 0, sizeof(Packet));
    TEST_ASSERT_EQUAL_UINT8_ARRAY((uint8_t *)&packet, (uint8_t *)&client.received_packet, sizeof(Packet));

    TEST_ASSERT_EQUAL(SOCKET_DISCONNECTED, client.connection_state);
    TEST_ASSERT_EQUAL(SOCKET_IDLE, client.state);
}

// socket_connect()
void GIVEN_NULL_ptrs_WHEN_socket_connect_called_THEN_SOCKET_TASK_REJECTED_returned()
{
    TEST_ASSERT_EQUAL(SOCKET_TASK_REJECTED, socket_connect(NULL, "127.0.0.1", "8080"));
    TEST_ASSERT_EQUAL(SOCKET_TASK_REJECTED, socket_connect(&client, NULL, "8080"));
    TEST_ASSERT_EQUAL(SOCKET_TASK_REJECTED, socket_connect(&client, "127.0.0.1", NULL));

    TEST_ASSERT_EQUAL(SOCKET_TASK_REJECTED, socket_connect(NULL, NULL, "8080"));
    TEST_ASSERT_EQUAL(SOCKET_TASK_REJECTED, socket_connect(NULL, "127.0.0.1", NULL));
    TEST_ASSERT_EQUAL(SOCKET_TASK_REJECTED, socket_connect(&client, NULL, NULL));

    TEST_ASSERT_EQUAL(SOCKET_TASK_REJECTED, socket_connect(NULL, NULL, NULL));
}

void GIVEN_client_in_invalid_state_WHEN_socket_connect_called_THEN_SOCKET_TASK_REJECTED_returned()
{
    socket_init(&client, &esp32);
    client.connection_state = SOCKET_DISCONNECTED;
    client.state = SOCKET_SENDING;
    TEST_ASSERT_EQUAL(SOCKET_TASK_REJECTED, socket_connect(&client, "127.0.0.1", "8080"));
}

void GIVEN_client_already_connected_WHEN_socket_connect_called_THEN_SOCKET_TASK_REJECTED_returned()
{
    socket_init(&client, &esp32);
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_IDLE;
    TEST_ASSERT_EQUAL(SOCKET_TASK_REJECTED, socket_connect(&client, "127.0.0.1", "8080"));
}

void WHEN_socket_connect_called_THEN_send_command_set_properly()
{
    socket_connect(&client, "127.0.0.1", "8080");

    uint8_t expected_cmd[] = "AT+CIPSTART=\"TCP\",\"127.0.0.1\",8080\r\n";
    uint16_t expected_length = sizeof(expected_cmd) - 1;

    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_cmd, client.send_buffer, expected_length);
    TEST_ASSERT_EQUAL_UINT16(expected_length, client.send_length);
}

void WHEN_socket_connect_called_AND_scheduled_command_send_THEN_SOCKET_TASK_STARTED_returned_AND_connection_state_set_to_SOCKET_CONNECTING_SEND()
{
    SocketTaskStatus status = socket_connect(&client, "127.0.0.1", "8080");

    TEST_ASSERT_EQUAL(SOCKET_TASK_STARTED, status);
    TEST_ASSERT_EQUAL(SOCKET_CONNECTING_SEND, client.connection_state);
}

void WHEN_socket_connect_called_AND_esp_busy_THEN_SOCKET_TASK_BUSY_returned_AND_connection_state_stays_the_same()
{
    esp32_send_at_command_fake.return_val = ESP32_TASK_BUSY;

    SocketTaskStatus status = socket_connect(&client, "127.0.0.1", "8080");

    TEST_ASSERT_EQUAL(SOCKET_TASK_BUSY, status);
    TEST_ASSERT_EQUAL(SOCKET_DISCONNECTED, client.connection_state);
}

void WHEN_socket_connect_called_AND_esp_rejected_send_THEN_SOCKET_TASK_REJECTED_returned_AND_connection_state_stays_the_same()
{
    esp32_send_at_command_fake.return_val = ESP32_TASK_REJECTED;

    SocketTaskStatus status = socket_connect(&client, "127.0.0.1", "8080");

    TEST_ASSERT_EQUAL(SOCKET_TASK_REJECTED, status);
    TEST_ASSERT_EQUAL(SOCKET_DISCONNECTED, client.connection_state);
}

// socket_disconnect()
void GIVEN_NULL_ptr_WHEN_socket_disconnect_called_THEN_SOCKET_TASK_REJECTED_returned()
{
    SocketTaskStatus status = socket_disconnect(NULL);
    TEST_ASSERT_EQUAL(SOCKET_TASK_REJECTED, status);
}
void GIVEN_client_in_invalid_state_WHEN_socket_disconnect_called_THEN_SOCKET_TASK_REJECTED_returned()
{
    socket_init(&client, &esp32);
    client.state = SOCKET_RECEIVING;
    client.connection_state = SOCKET_CONNECTED;
    TEST_ASSERT_EQUAL(SOCKET_TASK_REJECTED, socket_disconnect(&client));
}

void GIVEN_client_already_disconnected_WHEN_socket_disconnect_called_THEN_SOCKET_TASK_REJECTED_returned()
{
    socket_init(&client, &esp32);
    client.state = SOCKET_IDLE;
    client.connection_state = SOCKET_DISCONNECTED;
    TEST_ASSERT_EQUAL(SOCKET_TASK_REJECTED, socket_disconnect(&client));
}

void GIVEN_SOCKET_CONNECTED_state_WHEN_socket_disconnect_called_AND_scheduled_command_send_THEN_SOCKET_TASK_STARTED_returned_AND_connection_state_set_to_SOCKET_DISCONNECTING_SEND()
{
    client.connection_state = SOCKET_CONNECTED;
    SocketTaskStatus status = socket_disconnect(&client);

    TEST_ASSERT_EQUAL(SOCKET_TASK_STARTED, status);
    TEST_ASSERT_EQUAL(SOCKET_DISCONNECTING_SEND, client.connection_state);
}

void WHEN_socket_disconnect_called_AND_esp_busy_THEN_SOCKET_TASK_BUSY_returned_AND_connection_state_stays_the_same()
{
    client.connection_state = SOCKET_CONNECTED;
    esp32_send_at_command_fake.return_val = ESP32_TASK_BUSY;

    SocketTaskStatus status = socket_disconnect(&client);

    TEST_ASSERT_EQUAL(SOCKET_TASK_BUSY, status);
    TEST_ASSERT_EQUAL(SOCKET_CONNECTED, client.connection_state);
}
void WHEN_socket_disconnect_called_AND_esp_rejected_send_THEN_SOCKET_TASK_REJECTED_returned_AND_connection_state_stays_the_same()
{
    client.connection_state = SOCKET_CONNECTED;
    esp32_send_at_command_fake.return_val = ESP32_TASK_REJECTED;

    SocketTaskStatus status = socket_disconnect(&client);

    TEST_ASSERT_EQUAL(SOCKET_TASK_REJECTED, status);
    TEST_ASSERT_EQUAL(SOCKET_CONNECTED, client.connection_state);
}

// socket_is_connected()
void GIVEN_NULL_ptr_WHEN_socket_is_connected_called_THEN_false_returned()
{
    TEST_ASSERT_FALSE(socket_is_connected(NULL));
}

void GIVEN_client_in_SOCKET_CONNECTED_state_WHEN_socket_is_connected_called_THEN_true_returned()
{
    client.connection_state = SOCKET_CONNECTED;
    TEST_ASSERT_TRUE(socket_is_connected(&client));
}
void GIVEN_client_in_other_than_SOCKET_CONNECTED_state_WHEN_socket_is_connected_called_THEN_false_returned()
{
    SocketConnectionState connection_states[] = {
        SOCKET_DISCONNECTED,
        SOCKET_DISCONNECTING_SEND,
        SOCKET_DISCONNECTING_RECEIVE,
        SOCKET_CONNECTING_SEND,
        SOCKET_CONNECTING_RECEIVE,
    };

    for(int i = 0; i < 5; i++) {
        socket_init(&client, &esp32);
        client.connection_state = connection_states[i];
        TEST_ASSERT_FALSE(socket_is_connected(&client));
    }
}

// socket_tick()
// SOCKET_DISCONNECTED
void GIVEN_SOCKET_DISCONNECTED_state_WHEN_socket_tick_called_THEN_state_stays_the_same()
{
    client.connection_state = SOCKET_DISCONNECTED;
    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_DISCONNECTED, client.connection_state);
}

// SOCKET_CONNECTING_SEND
void GIVEN_SOCKET_CONNECTING_SEND_state_WHEN_socket_tick_called_AND_esp_send_not_completed_THEN_connection_state_stays_the_same()
{
    client.connection_state = SOCKET_CONNECTING_SEND;
    esp32_is_send_complete_fake.return_val = false;
    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_CONNECTING_SEND, client.connection_state);
}

static bool esp32_is_send_complete_not_ok_status(const Esp32 *esp32, Esp32SendStatus *send_status)
{
    if(send_status) {
        *send_status = ESP32_SEND_TIMEOUT;
    }
    return true;
}

static bool esp32_is_send_complete_ok_status(const Esp32 *esp32, Esp32SendStatus *send_status)
{
    if(send_status) {
        *send_status = ESP32_SEND_OK;
    }
    return true;
}


void GIVEN_SOCKET_CONNECTING_SEND_state_WHEN_socket_tick_called_AND_esp_send_returned_not_ok_status_THEN_connection_state_transtions_to_SOCKET_DISCONNECTED()
{
    client.connection_state = SOCKET_CONNECTING_SEND;
    esp32_is_send_complete_fake.custom_fake = esp32_is_send_complete_not_ok_status;
    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_DISCONNECTED, client.connection_state);
}

void GIVEN_SOCKET_CONNECTING_SEND_state_WHEN_socket_tick_called_AND_esp_receive_started_THEN_connection_state_transtions_to_SOCKET_CONNECTING_RECEIVE()
{
    client.connection_state = SOCKET_CONNECTING_SEND;
    esp32_is_send_complete_fake.custom_fake = esp32_is_send_complete_ok_status;
    esp32_receive_at_response_fake.return_val = ESP32_TASK_STARTED;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_CONNECTING_RECEIVE, client.connection_state);
}

void GIVEN_SOCKET_CONNECTING_SEND_state_WHEN_socket_tick_called_AND_esp_receive_busy_THEN_connection_state_stays_the_same()
{
    client.connection_state = SOCKET_CONNECTING_SEND;
    esp32_is_send_complete_fake.custom_fake = esp32_is_send_complete_ok_status;
    esp32_receive_at_response_fake.return_val = ESP32_TASK_BUSY;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_CONNECTING_SEND, client.connection_state);
}

void GIVEN_SOCKET_CONNECTING_SEND_state_WHEN_socket_tick_called_AND_esp_receive_rejected_THEN_connection_state_transitions_to_SOCKET_DISCONNECTED()
{
    client.connection_state = SOCKET_CONNECTING_SEND;
    esp32_is_send_complete_fake.custom_fake = esp32_is_send_complete_ok_status;
    esp32_receive_at_response_fake.return_val = ESP32_TASK_REJECTED;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_DISCONNECTED, client.connection_state);
}

// SOCKET_CONNECTING_RECEIVE
void GIVEN_SOCKET_CONNECTING_RECEIVE_state_WHEN_socket_tick_called_AND_esp_response_not_ready_THEN_connection_state_stays_the_same()
{
    client.connection_state = SOCKET_CONNECTING_RECEIVE;
    esp32_is_response_ready_fake.return_val = false;
    
    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_CONNECTING_RECEIVE, client.connection_state);
}

static bool esp32_is_response_ready_status_ok(const Esp32 *esp32, Esp32ResponseStatus *response_status) 
{
    if(response_status) {
        *response_status = ESP32_RESPONSE_OK;
    }

    return true;
}

static bool esp32_is_response_ready_status_not_ok(const Esp32 *esp32, Esp32ResponseStatus *response_status) 
{
    if(response_status) {
        *response_status = ESP32_RESPONSE_TIMEOUT;
    }

    return true;
}

void GIVEN_SOCKET_CONNECTION_RECEIVE_state_WHEN_socket_tick_called_AND_esp_response_ready_AND_not_ok_THEN_connection_state_transtions_to_SOCKET_DISCONNECTED()
{
    client.connection_state = SOCKET_CONNECTING_RECEIVE;
    esp32_is_response_ready_fake.custom_fake = esp32_is_response_ready_status_not_ok;
    
    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_DISCONNECTED, client.connection_state);
}

void GIVEN_SOCKET_CONNECTION_RECEIVE_state_WHEN_socket_tick_called_AND_esp_response_ready_AND_ok_THEN_sequence_numbers_are_reset_AND_connection_state_transtions_to_SOCKET_CONNECTED()
{
    client.connection_state = SOCKET_CONNECTING_RECEIVE;
    client.last_received_sequence_number = 10;
    client.last_send_sequence_number = 11;
    client.sequence_number = 11;

    esp32_is_response_ready_fake.custom_fake = esp32_is_response_ready_status_ok;
    
    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_CONNECTED, client.connection_state);
    TEST_ASSERT_EQUAL_INT16(-1, client.last_received_sequence_number);
    TEST_ASSERT_EQUAL_INT16(-1, client.last_send_sequence_number);
    TEST_ASSERT_EQUAL_UINT8(0, client.sequence_number);
}

// SOCKET_DISCONNECTING_SEND
void GIVEN_SOCKET_DISCONNECTING_SEND_state_WHEN_socket_tick_called_AND_esp_send_not_completed_THEN_connection_state_stays_the_same()
{
    client.connection_state = SOCKET_DISCONNECTING_SEND;
    esp32_is_send_complete_fake.return_val = false;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_DISCONNECTING_SEND, client.connection_state);
}

void GIVEN_SOCKET_DISCONNECTING_SEND_state_WHEN_socket_tick_called_AND_esp_send_returned_not_ok_status_THEN_connection_state_transtions_to_SOCKET_CONNECTED()
{
    client.connection_state = SOCKET_DISCONNECTING_SEND;
    esp32_is_send_complete_fake.custom_fake= esp32_is_send_complete_not_ok_status;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_CONNECTED, client.connection_state);
}

void GIVEN_SOCKET_DISCONNECTING_SEND_state_WHEN_socket_tick_called_AND_esp_receive_started_THEN_connection_state_transtions_to_SOCKET_DISCONNECTING_RECEIVE()
{
    client.connection_state = SOCKET_DISCONNECTING_SEND;
    esp32_is_send_complete_fake.custom_fake = esp32_is_send_complete_ok_status;
    esp32_receive_at_response_fake.return_val = ESP32_TASK_STARTED;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_DISCONNECTING_RECEIVE, client.connection_state);
}

void GIVEN_SOCKET_DISCONNECTION_SEND_state_WHEN_socket_tick_called_AND_esp_receive_busy_THEN_connection_state_stays_the_same()
{
    client.connection_state = SOCKET_DISCONNECTING_SEND;
    esp32_is_send_complete_fake.custom_fake = esp32_is_send_complete_ok_status;
    esp32_receive_at_response_fake.return_val = ESP32_TASK_BUSY;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_DISCONNECTING_SEND, client.connection_state);
}

void GIVEN_SOCKET_DISCONNECTION_SEND_state_WHEN_socket_tick_called_AND_esp_receive_rejected_THEN_connection_state_transitions_to_SOCKET_CONNECTED()
{
    client.connection_state = SOCKET_DISCONNECTING_SEND;
    esp32_is_send_complete_fake.custom_fake = esp32_is_send_complete_ok_status;
    esp32_receive_at_response_fake.return_val = ESP32_TASK_REJECTED;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_CONNECTED, client.connection_state);
}

// SOCKET_DISCONNECTING_RECEIVE
void GIVEN_SOCKET_DISCONNECTING_RECEIVE_state_WHEN_socket_tick_called_AND_esp_response_not_ready_THEN_connection_state_stays_the_same()
{
    client.connection_state = SOCKET_DISCONNECTING_RECEIVE;
    esp32_is_response_ready_fake.return_val = false;
    
    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_DISCONNECTING_RECEIVE, client.connection_state);
}

void GIVEN_SOCKET_DISCONNECTING_RECEIVE_state_WHEN_socket_tick_called_AND_esp_response_ready_AND_not_ok_THEN_connection_state_transtions_to_SOCKET_CONNECTED()
{
    client.connection_state = SOCKET_DISCONNECTING_RECEIVE;
    esp32_is_response_ready_fake.custom_fake = esp32_is_response_ready_status_not_ok;
    
    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_CONNECTED, client.connection_state);
}

void GIVEN_SOCKET_DISCONNECTING_RECEIVE_state_WHEN_socket_tick_called_AND_esp_response_ready_AND_ok_THEN_sequence_numbers_are_reset_AND_connection_state_transtions_to_SOCKET_DISCONNECTED()
{
    client.connection_state = SOCKET_DISCONNECTING_RECEIVE;
    client.last_received_sequence_number = 10;
    client.last_send_sequence_number = 11;
    client.sequence_number = 11;

    esp32_is_response_ready_fake.custom_fake = esp32_is_response_ready_status_ok;
    
    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_DISCONNECTED, client.connection_state);
    TEST_ASSERT_EQUAL_INT16(-1, client.last_received_sequence_number);
    TEST_ASSERT_EQUAL_INT16(-1, client.last_send_sequence_number);
    TEST_ASSERT_EQUAL_UINT8(0, client.sequence_number);
}

// SOCKET_CONNECTED
// SOCKET_SENDING
void GIVEN_SOCKET_SENDING_state_WHEN_socket_tick_called_AND_esp_send_not_complete_THEN_state_stays_the_same()
{
    client.state = SOCKET_SENDING;
    client.connection_state = SOCKET_CONNECTED;

    esp32_is_send_complete_fake.return_val = false;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_SENDING, client.state);
    TEST_ASSERT_EQUAL(SOCKET_CONNECTED, client.connection_state);
}

void GIVEN_SOCKET_SENDING_state_WHEN_socket_tick_called_AND_esp_send_status_not_ok_THEN_state_transitions_to_SOCKET_IDLE()
{
    client.state = SOCKET_SENDING;
    client.connection_state = SOCKET_CONNECTED;

    esp32_is_send_complete_fake.custom_fake = esp32_is_send_complete_not_ok_status;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_IDLE, client.state);
    TEST_ASSERT_EQUAL(SOCKET_CONNECTED, client.connection_state);
}

void GIVEN_SOCKET_SENDING_state_WHEN_socket_tick_called_AND_esp_send_status_ok_AND_esp_receive_started_THEN_transitions_to_SOCKET_RECEIVING_STATUS()
{
    client.state = SOCKET_SENDING;
    client.connection_state = SOCKET_CONNECTED;

    esp32_is_send_complete_fake.custom_fake = esp32_is_send_complete_ok_status;
    esp32_receive_bin_response_fake.return_val = ESP32_TASK_STARTED;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_RECEIVING_STATUS, client.state);
    TEST_ASSERT_EQUAL(SOCKET_CONNECTED, client.connection_state);
}

void GIVEN_SOCKET_SENDING_state_WHEN_socket_tick_called_AND_esp_send_status_ok_AND_esp_receive_busy_THEN_state_stays_the_same()
{
    client.state = SOCKET_SENDING;
    client.connection_state = SOCKET_CONNECTED;

    esp32_is_send_complete_fake.custom_fake = esp32_is_send_complete_ok_status;
    esp32_receive_bin_response_fake.return_val = ESP32_TASK_BUSY;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_SENDING, client.state);
    TEST_ASSERT_EQUAL(SOCKET_CONNECTED, client.connection_state);
}

void GIVEN_SOCKET_SENDING_state_WHEN_socket_tick_called_AND_esp_send_status_ok_AND_esp_receive_rejected_THEN_state_transtions_to_SOCKET_IDLE()
{
    client.state = SOCKET_SENDING;
    client.connection_state = SOCKET_CONNECTED;

    esp32_is_send_complete_fake.custom_fake = esp32_is_send_complete_ok_status;
    esp32_receive_bin_response_fake.return_val = ESP32_TASK_REJECTED;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_IDLE, client.state);
    TEST_ASSERT_EQUAL(SOCKET_CONNECTED, client.connection_state);
}

// SOCKET_RECEIVING_STATUS
void GIVEN_SOCKET_RECEIVING_STATUS_state_WHEN_socket_tick_called_AND_esp_response_not_ready_THEN_state_stays_the_same()
{
    client.state = SOCKET_RECEIVING_STATUS;
    client.connection_state = SOCKET_CONNECTED;

    esp32_is_response_ready_fake.return_val = false;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_RECEIVING_STATUS, client.state);
    TEST_ASSERT_EQUAL(SOCKET_CONNECTED, client.connection_state);
}

void GIVEN_SOCKET_RECEIVING_STATUS_state_WHEN_socket_tick_called_AND_esp_response_not_ok_THEN_state_transitions_to_SOCKET_IDLE()
{
    client.state = SOCKET_RECEIVING_STATUS;
    client.connection_state = SOCKET_CONNECTED;

    esp32_is_response_ready_fake.custom_fake = esp32_is_response_ready_status_not_ok;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_IDLE, client.state);
    TEST_ASSERT_EQUAL(SOCKET_CONNECTED, client.connection_state);
}

static uint8_t mock_response[] = {
    0xca,
    0xfe,
    0xba,
    0xbe
};

static uint8_t mock_packet_data[] = {
    0xaa,
    0xbb,
    0xcc,
    0xdd
};
static uint16_t mock_packet_data_length = sizeof(mock_packet_data) / sizeof(mock_packet_data[0]);

static bool esp32_get_ack_packet_response(Esp32 *esp32, uint8_t **response, uint16_t *response_length)
{
    if(response) {
        *response = mock_response;
    }

    if(response_length) {
        *response_length = sizeof(mock_response);
    }

    return true;
}

static bool valid_ack_packet_from_bytes_mock(uint8_t *bytes, const uint16_t length, Packet *packet) 
{
    packet->sync_bytes = PACKET_SYNC_BYTES;
    packet->type = ACK;
    packet->sequence_number = 5;
    packet->length = 0;
    packet->data = NULL;
    packet->crc = 0xfefe;

    return true;
}

void GIVEN_SOCKET_RECEIVING_STATUS_state_WHEN_socket_tick_called_AND_esp_response_ok_AND_received_valid_packet_THEN_state_transtions_to_SOCKET_PROCESSING_STATUS()
{
    client.state = SOCKET_RECEIVING_STATUS;
    client.connection_state = SOCKET_CONNECTED;

    esp32_is_response_ready_fake.custom_fake = esp32_is_response_ready_status_ok;
    esp32_get_response_fake.custom_fake = esp32_get_ack_packet_response;
    packet_from_bytes_fake.custom_fake = valid_ack_packet_from_bytes_mock;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_PROCESSING_STATUS, client.state);
    TEST_ASSERT_EQUAL(SOCKET_CONNECTED, client.connection_state);
}

void GIVEN_SOCKET_RECEIVING_STATUS_state_WHEN_socket_tick_called_AND_esp_response_ok_AND_received_invalid_packet_THEN_state_transitions_to_SOCKET_IDLE() 
{
    client.state = SOCKET_RECEIVING_STATUS;
    client.connection_state = SOCKET_CONNECTED;

    esp32_is_response_ready_fake.custom_fake = esp32_is_response_ready_status_ok;
    esp32_get_response_fake.custom_fake = esp32_get_ack_packet_response;
    packet_from_bytes_fake.return_val = false;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_IDLE, client.state);
    TEST_ASSERT_EQUAL(SOCKET_CONNECTED, client.connection_state);
}

// SOCKET_PROCESSING_STATUS
void GIVEN_SOCKET_PROCESSING_STATUS_state_AND_resend_counter_below_limit_WHEN_socket_tick_called_AND_crc_is_valid_AND_packet_type_RESEND_THEN_schedules_resend_of_last_send_packet_AND_transitions_to_SOCKET_SENDING_STATE_and_increments_resend_counter()
{
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_PROCESSING_STATUS;
    client.resend_counter = MAX_RESEND_COUNT;
    client.last_received_sequence_number = 3;
    client.last_send_sequence_number = 4;

    client.received_packet.type = RESEND;
    client.received_packet.sequence_number = 4;

    packet_verify_crc_fake.return_val = true;
    esp32_send_binary_fake.return_val = ESP32_TASK_STARTED;

    socket_tick(&client);

    TEST_ASSERT_EQUAL_PTR(&client.received_packet, packet_verify_crc_fake.arg0_val);
    TEST_ASSERT_EQUAL(client.state, SOCKET_SENDING);
    TEST_ASSERT_EQUAL(1, esp32_send_binary_fake.call_count);
    TEST_ASSERT_EQUAL_UINT8(MAX_RESEND_COUNT + 1, client.resend_counter);
    TEST_ASSERT_EQUAL_INT16(3, client.last_received_sequence_number);
    TEST_ASSERT_EQUAL_INT16(4, client.last_send_sequence_number);
}

void GIVEN_SOCKET_PROCESSING_STATUS_state_AND_resend_counter_below_limit_WHEN_socket_tick_called_AND_crc_is_valid_AND_packet_type_RESEND_AND_esp_busy_THEN_state_stays_the_same_AND_resend_counter_not_incremented()
{
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_PROCESSING_STATUS;
    client.resend_counter = MAX_RESEND_COUNT;
    client.last_received_sequence_number = 3;
    client.last_send_sequence_number = 4;

    client.received_packet.type = RESEND;
    client.received_packet.sequence_number = 4;

    packet_verify_crc_fake.return_val = true;
    esp32_send_binary_fake.return_val = ESP32_TASK_BUSY;

    socket_tick(&client);

    TEST_ASSERT_EQUAL_PTR(&client.received_packet, packet_verify_crc_fake.arg0_val);
    TEST_ASSERT_EQUAL(client.state, SOCKET_PROCESSING_STATUS);
    TEST_ASSERT_EQUAL(1, esp32_send_binary_fake.call_count);
    TEST_ASSERT_EQUAL_UINT8(MAX_RESEND_COUNT, client.resend_counter);
    TEST_ASSERT_EQUAL_INT16(3, client.last_received_sequence_number);
    TEST_ASSERT_EQUAL_INT16(4, client.last_send_sequence_number);
}

void GIVEN_SOCKET_PROCESSING_STATUS_state_AND_resend_counter_below_limit_WHEN_socket_tick_called_AND_crc_is_valid_AND_packet_type_RESEND_AND_esp_rejected_send_THEN_state_transtions_to_SOCKET_IDLE_AND_resend_counter_not_incremented()
{
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_PROCESSING_STATUS;
    client.resend_counter = MAX_RESEND_COUNT;
    client.last_received_sequence_number = 3;
    client.last_send_sequence_number = 4;

    client.received_packet.type = RESEND;
    client.received_packet.sequence_number = 4;

    packet_verify_crc_fake.return_val = true;
    esp32_send_binary_fake.return_val = ESP32_TASK_REJECTED;

    socket_tick(&client);

    TEST_ASSERT_EQUAL_PTR(&client.received_packet, packet_verify_crc_fake.arg0_val);
    TEST_ASSERT_EQUAL(client.state, SOCKET_IDLE);
    TEST_ASSERT_EQUAL(1, esp32_send_binary_fake.call_count);
    TEST_ASSERT_EQUAL_UINT8(MAX_RESEND_COUNT, client.resend_counter);
    TEST_ASSERT_EQUAL_INT16(3, client.last_received_sequence_number);
    TEST_ASSERT_EQUAL_INT16(4, client.last_send_sequence_number);
}

void GIVEN_SOCKET_PROCESSING_STATUS_state_AND_resend_counter_hit_limit_WHEN_socket_tick_called_AND_crc_is_valid_AND_packet_type_RESEND_THEN_state_transtions_to_SOCKET_IDLE_AND_resend_counter_not_incremented()
{
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_PROCESSING_STATUS;
    client.resend_counter = MAX_RESEND_COUNT + 1;
    client.last_received_sequence_number = 3;
    client.last_send_sequence_number = 4;

    client.received_packet.type = RESEND;
    client.received_packet.sequence_number = 4;

    packet_verify_crc_fake.return_val = true;
    esp32_send_binary_fake.return_val = ESP32_TASK_STARTED;

    socket_tick(&client);

    TEST_ASSERT_EQUAL_PTR(&client.received_packet, packet_verify_crc_fake.arg0_val);
    TEST_ASSERT_EQUAL(client.state, SOCKET_IDLE);
    TEST_ASSERT_EQUAL(0, esp32_send_binary_fake.call_count);
    TEST_ASSERT_EQUAL_UINT8(MAX_RESEND_COUNT + 1, client.resend_counter);
    TEST_ASSERT_EQUAL_INT16(3, client.last_received_sequence_number);
    TEST_ASSERT_EQUAL_INT16(4, client.last_send_sequence_number);
}

void GIVEN_SOCKET_PROCESSING_STATUS_state_AND_resend_counter_below_limit_WHEN_socket_tick_called_AND_crc_is_invalid_THEN_schedules_resend_of_last_send_packet_AND_transitions_to_SOCKET_SENDING_STATE_and_increments_resend_counter()
{
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_PROCESSING_STATUS;
    client.resend_counter = MAX_RESEND_COUNT;
    client.last_received_sequence_number = 3;
    client.last_send_sequence_number = 4;

    client.received_packet.type = RESEND;
    client.received_packet.sequence_number = 4;

    packet_verify_crc_fake.return_val = false;
    esp32_send_binary_fake.return_val = ESP32_TASK_STARTED;

    socket_tick(&client);

    TEST_ASSERT_EQUAL_PTR(&client.received_packet, packet_verify_crc_fake.arg0_val);
    TEST_ASSERT_EQUAL(client.state, SOCKET_SENDING);
    TEST_ASSERT_EQUAL(1, esp32_send_binary_fake.call_count);
    TEST_ASSERT_EQUAL_UINT8(MAX_RESEND_COUNT + 1, client.resend_counter);
    TEST_ASSERT_EQUAL_INT16(3, client.last_received_sequence_number);
    TEST_ASSERT_EQUAL_INT16(4, client.last_send_sequence_number);
}

void GIVEN_SOCKET_PROCESSING_STATUS_state_AND_resend_counter_below_limit_WHEN_socket_tick_called_AND_crc_is_invalid_AND_esp_busy_THEN_state_stays_the_same_AND_resend_counter_not_incremented()
{
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_PROCESSING_STATUS;
    client.resend_counter = MAX_RESEND_COUNT;
    client.last_received_sequence_number = 3;
    client.last_send_sequence_number = 4;

    client.received_packet.type = RESEND;
    client.received_packet.sequence_number = 4;

    packet_verify_crc_fake.return_val = false;
    esp32_send_binary_fake.return_val = ESP32_TASK_BUSY;

    socket_tick(&client);

    TEST_ASSERT_EQUAL_PTR(&client.received_packet, packet_verify_crc_fake.arg0_val);
    TEST_ASSERT_EQUAL(client.state, SOCKET_PROCESSING_STATUS);
    TEST_ASSERT_EQUAL(1, esp32_send_binary_fake.call_count);
    TEST_ASSERT_EQUAL_UINT8(MAX_RESEND_COUNT, client.resend_counter);
    TEST_ASSERT_EQUAL_INT16(3, client.last_received_sequence_number);
    TEST_ASSERT_EQUAL_INT16(4, client.last_send_sequence_number);
}

void GIVEN_SOCKET_PROCESSING_STATUS_state_AND_resend_counter_below_limit_WHEN_socket_tick_called_AND_crc_is_invalid_AND_esp_rejected_send_THEN_state_transtions_to_SOCKET_IDLE_AND_resend_counter_not_incremented()
{
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_PROCESSING_STATUS;
    client.resend_counter = MAX_RESEND_COUNT;
    client.last_received_sequence_number = 3;
    client.last_send_sequence_number = 4;

    client.received_packet.type = RESEND;
    client.received_packet.sequence_number = 4;

    packet_verify_crc_fake.return_val = false;
    esp32_send_binary_fake.return_val = ESP32_TASK_REJECTED;

    socket_tick(&client);

    TEST_ASSERT_EQUAL_PTR(&client.received_packet, packet_verify_crc_fake.arg0_val);
    TEST_ASSERT_EQUAL(client.state, SOCKET_IDLE);
    TEST_ASSERT_EQUAL(1, esp32_send_binary_fake.call_count);
    TEST_ASSERT_EQUAL_UINT8(MAX_RESEND_COUNT, client.resend_counter);
    TEST_ASSERT_EQUAL_INT16(3, client.last_received_sequence_number);
    TEST_ASSERT_EQUAL_INT16(4, client.last_send_sequence_number);
}

void GIVEN_SOCKET_PROCESSING_STATUS_state_AND_resend_counter_hit_limit_WHEN_socket_tick_called_AND_crc_is_invalid_THEN_state_transtions_to_SOCKET_IDLE_AND_resend_counter_not_incremented()
{
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_PROCESSING_STATUS;
    client.resend_counter = MAX_RESEND_COUNT + 1;
    client.last_received_sequence_number = 3;
    client.last_send_sequence_number = 4;

    client.received_packet.type = RESEND;
    client.received_packet.sequence_number = 4;

    packet_verify_crc_fake.return_val = false;
    esp32_send_binary_fake.return_val = ESP32_TASK_REJECTED;

    socket_tick(&client);

    TEST_ASSERT_EQUAL_PTR(&client.received_packet, packet_verify_crc_fake.arg0_val);
    TEST_ASSERT_EQUAL(client.state, SOCKET_IDLE);
    TEST_ASSERT_EQUAL(0, esp32_send_binary_fake.call_count);
    TEST_ASSERT_EQUAL_UINT8(MAX_RESEND_COUNT + 1, client.resend_counter);
    TEST_ASSERT_EQUAL_INT16(3, client.last_received_sequence_number);
    TEST_ASSERT_EQUAL_INT16(4, client.last_send_sequence_number);
}

void GIVEN_SOCKET_PROCESSING_STATUS_state_WHEN_socket_tick_called_AND_crc_is_valid_AND_packet_is_not_ACK_THEN_state_transitions_to_SOCKET_RECEIVE_STATUS()
{
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_PROCESSING_STATUS;
    client.resend_counter = MAX_RESEND_COUNT;
    client.last_received_sequence_number = 3;
    client.last_send_sequence_number = 4;

    client.received_packet.type = DATA;
    client.received_packet.sequence_number = 4;

    packet_verify_crc_fake.return_val = true;
    esp32_send_binary_fake.return_val = ESP32_TASK_STARTED;

    socket_tick(&client);

    TEST_ASSERT_EQUAL_PTR(&client.received_packet, packet_verify_crc_fake.arg0_val);
    TEST_ASSERT_EQUAL(client.state, SOCKET_RECEIVING_STATUS);
    TEST_ASSERT_EQUAL(0, esp32_send_binary_fake.call_count);
    TEST_ASSERT_EQUAL_UINT8(MAX_RESEND_COUNT, client.resend_counter);
    TEST_ASSERT_EQUAL_INT16(3, client.last_received_sequence_number);
    TEST_ASSERT_EQUAL_INT16(4, client.last_send_sequence_number);
}

void GIVEN_SOCKET_PROCESSING_STATUS_state_WHEN_socket_tick_called_AND_crc_is_valid_AND_packet_is_ACK_AND_packet_sequence_number_matches_client_sequence_number_THEN_state_transitions_to_SOCKET_IDLE_AND_sequence_number_not_incremented()
{
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_PROCESSING_STATUS;
    client.resend_counter = MAX_RESEND_COUNT;
    client.last_received_sequence_number = 3;
    client.last_send_sequence_number = 4;

    client.received_packet.type = ACK;
    client.received_packet.sequence_number = 4;

    packet_verify_crc_fake.return_val = true;
    esp32_send_binary_fake.return_val = ESP32_TASK_STARTED;

    socket_tick(&client);

    TEST_ASSERT_EQUAL_PTR(&client.received_packet, packet_verify_crc_fake.arg0_val);
    TEST_ASSERT_EQUAL(client.state, SOCKET_IDLE);
    TEST_ASSERT_EQUAL(0, esp32_send_binary_fake.call_count);
    TEST_ASSERT_EQUAL_UINT8(MAX_RESEND_COUNT, client.resend_counter);
    TEST_ASSERT_EQUAL_INT16(3, client.last_received_sequence_number);
    TEST_ASSERT_EQUAL_INT16(4, client.last_send_sequence_number);
}

void GIVEN_SOCKET_PROCESSING_STATUS_state_WHEN_socket_tick_called_AND_crc_is_valid_AND_packet_is_ACK_AND_packet_sequence_number_does_not_match_client_sequence_number_THEN_state_transitions_to_SOCKET_RECEIVING_STATUS_AND_sequence_number_not_incremented()
{
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_PROCESSING_STATUS;
    client.resend_counter = MAX_RESEND_COUNT;
    client.last_received_sequence_number = 3;
    client.last_send_sequence_number = 4;

    client.received_packet.type = ACK;
    client.received_packet.sequence_number = 3;

    packet_verify_crc_fake.return_val = true;
    esp32_send_binary_fake.return_val = ESP32_TASK_STARTED;

    socket_tick(&client);

    TEST_ASSERT_EQUAL_PTR(&client.received_packet, packet_verify_crc_fake.arg0_val);
    TEST_ASSERT_EQUAL(client.state, SOCKET_RECEIVING_STATUS);
    TEST_ASSERT_EQUAL(0, esp32_send_binary_fake.call_count);
    TEST_ASSERT_EQUAL_UINT8(MAX_RESEND_COUNT, client.resend_counter);
    TEST_ASSERT_EQUAL_INT16(3, client.last_received_sequence_number);
    TEST_ASSERT_EQUAL_INT16(4, client.last_send_sequence_number);
}

// SOCKET_RECEIVEING
void GIVEN_SOCKET_RECEIVING_state_WHEN_socket_tick_called_AND_esp_response_not_ready_THEN_state_stays_the_same()
{
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_RECEIVING;

    esp32_is_response_ready_fake.return_val = false;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_RECEIVING, client.state);
    TEST_ASSERT_EQUAL(1, esp32_is_response_ready_fake.call_count);
}

void GIVEN_SOCKET_RECEIVING_state_WHEN_socket_tick_called_AND_esp_response_not_ok_THEN_state_transitions_to_SOCKET_IDLE()
{
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_RECEIVING;

    esp32_is_response_ready_fake.custom_fake = esp32_is_response_ready_status_not_ok;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_IDLE, client.state);
    TEST_ASSERT_EQUAL(1, esp32_is_response_ready_fake.call_count);
}

void GIVEN_SOCKET_RECEIVING_state_WHEN_socket_tick_called_AND_esp_response_ok_AND_failed_to_parse_packet_THEN_state_transitions_to_SOCKET_IDLE()
{
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_RECEIVING;

    esp32_is_response_ready_fake.custom_fake = esp32_is_response_ready_status_ok;
    esp32_get_response_fake.custom_fake = esp32_get_ack_packet_response;
    packet_from_bytes_fake.return_val = false;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_IDLE, client.state);
    TEST_ASSERT_EQUAL(1, esp32_is_response_ready_fake.call_count);
    TEST_ASSERT_EQUAL(1, esp32_get_response_fake.call_count);
    TEST_ASSERT_EQUAL(1, packet_from_bytes_fake.call_count);
}

void GIVEN_SOCKET_RECEIVING_state_WHEN_socket_tick_called_AND_esp_response_ok_THEN_state_transitions_to_SOCKET_PROCESSING_RECEIVED_PACKET_AND_sets_received_packet()
{
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_RECEIVING;

    esp32_is_response_ready_fake.custom_fake = esp32_is_response_ready_status_ok;
    esp32_get_response_fake.custom_fake = esp32_get_ack_packet_response;
    packet_from_bytes_fake.custom_fake = valid_ack_packet_from_bytes_mock;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(SOCKET_PROCESSING_RECEIVED_PACKET, client.state);
    TEST_ASSERT_EQUAL(1, esp32_is_response_ready_fake.call_count);
    TEST_ASSERT_EQUAL(1, esp32_get_response_fake.call_count);
    TEST_ASSERT_EQUAL(1, packet_from_bytes_fake.call_count);

    Packet *actual_packet = &client.received_packet;

    TEST_ASSERT_EQUAL(ACK, actual_packet->type);
    TEST_ASSERT_EQUAL(PACKET_SYNC_BYTES, actual_packet->sync_bytes);
    TEST_ASSERT_EQUAL(0, actual_packet->length);
    TEST_ASSERT_EQUAL_PTR(NULL, actual_packet->data);
    TEST_ASSERT_EQUAL(5, actual_packet->sequence_number);
    TEST_ASSERT_EQUAL_UINT16(0xfefe, actual_packet->crc);
}

static bool status_packet_create(Packet *packet, PacketType type, uint8_t sequence_number)
{
    if(!packet) return false;

    packet->sync_bytes = PACKET_SYNC_BYTES;
    packet->type = type;
    packet->sequence_number = sequence_number;
    packet->length = 0;
    packet->data = NULL;
    packet->crc = 0xfefe;

    return true;
}

static uint8_t mock_status_packet_bytes[] = { 0xca, 0xfe, 0xba, 0xbe };

static bool status_packet_to_bytes(const Packet *packet, uint8_t *buffer, uint16_t max_length, uint16_t *actual_length)
{
    if(!packet || !buffer) return false;

    memcpy(buffer, mock_status_packet_bytes, sizeof(mock_status_packet_bytes) - 1);
    *actual_length = sizeof(mock_status_packet_bytes) - 1;
    return true;
}

// SOCKET_PROCESSING_RECEIVED_PACKET
void GIVEN_SOCKET_PROCESSING_RECEIVED_PACKET_state_WHEN_socket_tick_called_AND_crc_invalid_AND_esp_send_busy_THEN_state_stays_the_same()
{
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_PROCESSING_RECEIVED_PACKET;
    client.last_received_sequence_number = 3;
    client.last_send_sequence_number = 4;
    client.sequence_number = 5;
    
    packet_verify_crc_fake.return_val = false;
    packet_create_status_fake.custom_fake = status_packet_create;
    packet_to_bytes_fake.custom_fake = status_packet_to_bytes;
    esp32_send_binary_fake.return_val = ESP32_TASK_BUSY;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(client.state, SOCKET_PROCESSING_RECEIVED_PACKET);
    TEST_ASSERT_EQUAL(1, packet_verify_crc_fake.call_count);
    TEST_ASSERT_EQUAL(1, esp32_send_binary_fake.call_count);

    uint8_t *expected_send_buffer = mock_status_packet_bytes;
    uint16_t expected_send_length = sizeof(mock_status_packet_bytes) - 1;

    uint8_t *actual_send_buffer = esp32_send_binary_fake.arg1_val;
    uint16_t actual_send_length = esp32_send_binary_fake.arg2_val;

    TEST_ASSERT_EQUAL(RESEND, packet_create_status_fake.arg1_val);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_send_buffer, client.send_buffer, expected_send_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_send_buffer, actual_send_buffer, expected_send_length);
    TEST_ASSERT_EQUAL_UINT16(expected_send_length, client.send_length);
    TEST_ASSERT_EQUAL_UINT16(expected_send_length, actual_send_length);
}

void GIVEN_SOCKET_PROCESSING_RECEIVED_PACKET_state_WHEN_socket_tick_called_AND_crc_invalid_AND_esp_send_rejected_THEN_state_transitions_to_SOCKET_IDLE()
{
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_PROCESSING_RECEIVED_PACKET;
    client.last_received_sequence_number = 3;
    client.last_send_sequence_number = 4;
    client.sequence_number = 5;
    
    packet_verify_crc_fake.return_val = false;
    packet_create_status_fake.custom_fake = status_packet_create;
    packet_to_bytes_fake.custom_fake = status_packet_to_bytes;
    esp32_send_binary_fake.return_val = ESP32_TASK_REJECTED;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(client.state, SOCKET_IDLE);
    TEST_ASSERT_EQUAL(1, packet_verify_crc_fake.call_count);
    TEST_ASSERT_EQUAL(1, esp32_send_binary_fake.call_count);

    uint8_t *expected_send_buffer = mock_status_packet_bytes;
    uint16_t expected_send_length = sizeof(mock_status_packet_bytes) - 1;

    uint8_t *actual_send_buffer = esp32_send_binary_fake.arg1_val;
    uint16_t actual_send_length = esp32_send_binary_fake.arg2_val;

    TEST_ASSERT_EQUAL(RESEND, packet_create_status_fake.arg1_val);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_send_buffer, client.send_buffer, expected_send_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_send_buffer, actual_send_buffer, expected_send_length);
    TEST_ASSERT_EQUAL_UINT16(expected_send_length, client.send_length);
    TEST_ASSERT_EQUAL_UINT16(expected_send_length, actual_send_length);
}

void GIVEN_SOCKET_PROCESSING_RECEIVED_PACKET_state_WHEN_socket_tick_called_AND_crc_invalid_AND_esp_send_started_THEN_state_transitions_to_SOCKET_RECEIVING()
{
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_PROCESSING_RECEIVED_PACKET;
    client.last_received_sequence_number = 3;
    client.last_send_sequence_number = 4;
    client.sequence_number = 5;
    
    packet_verify_crc_fake.return_val = false;
    packet_create_status_fake.custom_fake = status_packet_create;
    packet_to_bytes_fake.custom_fake = status_packet_to_bytes;
    esp32_send_binary_fake.return_val = ESP32_TASK_STARTED;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(client.state, SOCKET_RECEIVING);
    TEST_ASSERT_EQUAL(1, packet_verify_crc_fake.call_count);
    TEST_ASSERT_EQUAL(1, esp32_send_binary_fake.call_count);

    uint8_t *expected_send_buffer = mock_status_packet_bytes;
    uint16_t expected_send_length = sizeof(mock_status_packet_bytes) - 1;

    uint8_t *actual_send_buffer = esp32_send_binary_fake.arg1_val;
    uint16_t actual_send_length = esp32_send_binary_fake.arg2_val;

    TEST_ASSERT_EQUAL(RESEND, packet_create_status_fake.arg1_val);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_send_buffer, client.send_buffer, expected_send_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_send_buffer, actual_send_buffer, expected_send_length);
    TEST_ASSERT_EQUAL_UINT16(expected_send_length, client.send_length);
    TEST_ASSERT_EQUAL_UINT16(expected_send_length, actual_send_length);
}

void GIVEN_SOCKET_PROCESSING_RECEIVED_PACKET_state_WHEN_socket_tick_called_AND_received_packet_not_DATA_THEN_state_transitions_to_SOCKET_RECEIVING()
{
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_PROCESSING_RECEIVED_PACKET;
    client.last_received_sequence_number = 3;
    client.last_send_sequence_number = 4;
    client.sequence_number = 5;

    client.received_packet.type = ACK;
    
    packet_verify_crc_fake.return_val = true;
    packet_create_status_fake.custom_fake = status_packet_create;
    packet_to_bytes_fake.custom_fake = status_packet_to_bytes;
    esp32_send_binary_fake.return_val = ESP32_TASK_STARTED;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(client.state, SOCKET_RECEIVING);
    TEST_ASSERT_EQUAL(1, packet_verify_crc_fake.call_count);
    TEST_ASSERT_EQUAL(0, esp32_send_binary_fake.call_count);
}

void GIVEN_SOCKET_PROCESSING_RECEIVED_PACKET_state_WHEN_socket_tick_called_AND_client_last_received_sequence_number_matches_packet_sequence_number_AND_esp_send_scheduled_THEN_state_transitions_to_SOCKET_RECEIVING()
{
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_PROCESSING_RECEIVED_PACKET;
    client.last_received_sequence_number = 3;
    client.last_send_sequence_number = 4;
    client.sequence_number = 5;

    client.received_packet.type = DATA;
    client.received_packet.sequence_number = 3;
    
    packet_verify_crc_fake.return_val = true;
    packet_create_status_fake.custom_fake = status_packet_create;
    packet_to_bytes_fake.custom_fake = status_packet_to_bytes;
    esp32_send_binary_fake.return_val = ESP32_TASK_STARTED;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(client.state, SOCKET_RECEIVING);
    TEST_ASSERT_EQUAL(1, packet_verify_crc_fake.call_count);
    TEST_ASSERT_EQUAL(1, esp32_send_binary_fake.call_count);
    TEST_ASSERT_EQUAL(3, client.last_received_sequence_number);

    uint8_t *expected_send_buffer = mock_status_packet_bytes;
    uint16_t expected_send_length = sizeof(mock_status_packet_bytes) - 1;

    uint8_t *actual_send_buffer = esp32_send_binary_fake.arg1_val;
    uint16_t actual_send_length = esp32_send_binary_fake.arg2_val;

    TEST_ASSERT_EQUAL(ACK, packet_create_status_fake.arg1_val);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_send_buffer, client.send_buffer, expected_send_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_send_buffer, actual_send_buffer, expected_send_length);
    TEST_ASSERT_EQUAL_UINT16(expected_send_length, client.send_length);
    TEST_ASSERT_EQUAL_UINT16(expected_send_length, actual_send_length);
}

void GIVEN_SOCKET_PROCESSING_RECEIVED_PACKET_state_WHEN_socket_tick_called_AND_client_last_received_sequence_number_matches_packet_sequence_number_AND_esp_send_busy_THEN_state_stays_the_same()
{
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_PROCESSING_RECEIVED_PACKET;
    client.last_received_sequence_number = 3;
    client.last_send_sequence_number = 4;
    client.sequence_number = 5;

    client.received_packet.type = DATA;
    client.received_packet.sequence_number = 3;
    
    packet_verify_crc_fake.return_val = true;
    packet_create_status_fake.custom_fake = status_packet_create;
    packet_to_bytes_fake.custom_fake = status_packet_to_bytes;
    esp32_send_binary_fake.return_val = ESP32_TASK_BUSY;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(client.state, SOCKET_PROCESSING_RECEIVED_PACKET);
    TEST_ASSERT_EQUAL(1, packet_verify_crc_fake.call_count);
    TEST_ASSERT_EQUAL(1, esp32_send_binary_fake.call_count);
    TEST_ASSERT_EQUAL(3, client.last_received_sequence_number);

    uint8_t *expected_send_buffer = mock_status_packet_bytes;
    uint16_t expected_send_length = sizeof(mock_status_packet_bytes) - 1;

    uint8_t *actual_send_buffer = esp32_send_binary_fake.arg1_val;
    uint16_t actual_send_length = esp32_send_binary_fake.arg2_val;

    TEST_ASSERT_EQUAL(ACK, packet_create_status_fake.arg1_val);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_send_buffer, client.send_buffer, expected_send_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_send_buffer, actual_send_buffer, expected_send_length);
    TEST_ASSERT_EQUAL_UINT16(expected_send_length, client.send_length);
    TEST_ASSERT_EQUAL_UINT16(expected_send_length, actual_send_length);
}

void GIVEN_SOCKET_PROCESSING_RECEIVED_PACKET_state_WHEN_socket_tick_called_AND_client_last_received_sequence_number_matches_packet_sequence_number_AND_esp_send_rejected_THEN_state_transitions_to_SOCKET_IDLE()
{
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_PROCESSING_RECEIVED_PACKET;
    client.last_received_sequence_number = 3;
    client.last_send_sequence_number = 4;
    client.sequence_number = 5;

    client.received_packet.type = DATA;
    client.received_packet.sequence_number = 3;
    
    packet_verify_crc_fake.return_val = true;
    packet_create_status_fake.custom_fake = status_packet_create;
    packet_to_bytes_fake.custom_fake = status_packet_to_bytes;
    esp32_send_binary_fake.return_val = ESP32_TASK_REJECTED;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(client.state, SOCKET_IDLE);
    TEST_ASSERT_EQUAL(1, packet_verify_crc_fake.call_count);
    TEST_ASSERT_EQUAL(1, esp32_send_binary_fake.call_count);
    TEST_ASSERT_EQUAL(3, client.last_received_sequence_number);

    uint8_t *expected_send_buffer = mock_status_packet_bytes;
    uint16_t expected_send_length = sizeof(mock_status_packet_bytes) - 1;

    uint8_t *actual_send_buffer = esp32_send_binary_fake.arg1_val;
    uint16_t actual_send_length = esp32_send_binary_fake.arg2_val;

    TEST_ASSERT_EQUAL(ACK, packet_create_status_fake.arg1_val);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_send_buffer, client.send_buffer, expected_send_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_send_buffer, actual_send_buffer, expected_send_length);
    TEST_ASSERT_EQUAL_UINT16(expected_send_length, client.send_length);
    TEST_ASSERT_EQUAL_UINT16(expected_send_length, actual_send_length);
}

void GIVEN_SOCKET_PROCESSING_RECEIVED_PACKET_state_WHEN_socket_tick_called_AND_client_last_received_sequence_number_does_not_match_packet_sequence_number_AND_esp_send_scheduled_THEN_state_transitions_to_SOCKET_IDLE()
{
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_PROCESSING_RECEIVED_PACKET;
    client.last_received_sequence_number = 3;
    client.last_send_sequence_number = 4;
    client.sequence_number = 5;

    client.received_packet.type = DATA;
    client.received_packet.sequence_number = 4;
    
    packet_verify_crc_fake.return_val = true;
    packet_create_status_fake.custom_fake = status_packet_create;
    packet_to_bytes_fake.custom_fake = status_packet_to_bytes;
    esp32_send_binary_fake.return_val = ESP32_TASK_STARTED;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(client.state, SOCKET_IDLE);
    TEST_ASSERT_EQUAL(1, packet_verify_crc_fake.call_count);
    TEST_ASSERT_EQUAL(1, esp32_send_binary_fake.call_count);
    TEST_ASSERT_EQUAL(4, client.last_received_sequence_number);

    uint8_t *expected_send_buffer = mock_status_packet_bytes;
    uint16_t expected_send_length = sizeof(mock_status_packet_bytes) - 1;

    uint8_t *actual_send_buffer = esp32_send_binary_fake.arg1_val;
    uint16_t actual_send_length = esp32_send_binary_fake.arg2_val;

    TEST_ASSERT_EQUAL(ACK, packet_create_status_fake.arg1_val);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_send_buffer, client.send_buffer, expected_send_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_send_buffer, actual_send_buffer, expected_send_length);
    TEST_ASSERT_EQUAL_UINT16(expected_send_length, client.send_length);
    TEST_ASSERT_EQUAL_UINT16(expected_send_length, actual_send_length);
}

void GIVEN_SOCKET_PROCESSING_RECEIVED_PACKET_state_WHEN_socket_tick_called_AND_client_last_received_sequence_number_does_not_match_packet_sequence_number_AND_esp_send_busy_THEN_state_stays_the_same()
{
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_PROCESSING_RECEIVED_PACKET;
    client.last_received_sequence_number = 3;
    client.last_send_sequence_number = 4;
    client.sequence_number = 5;

    client.received_packet.type = DATA;
    client.received_packet.sequence_number = 4;
    
    packet_verify_crc_fake.return_val = true;
    packet_create_status_fake.custom_fake = status_packet_create;
    packet_to_bytes_fake.custom_fake = status_packet_to_bytes;
    esp32_send_binary_fake.return_val = ESP32_TASK_BUSY;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(client.state, SOCKET_PROCESSING_RECEIVED_PACKET);
    TEST_ASSERT_EQUAL(1, packet_verify_crc_fake.call_count);
    TEST_ASSERT_EQUAL(1, esp32_send_binary_fake.call_count);
    TEST_ASSERT_EQUAL(4, client.last_received_sequence_number);

    uint8_t *expected_send_buffer = mock_status_packet_bytes;
    uint16_t expected_send_length = sizeof(mock_status_packet_bytes) - 1;

    uint8_t *actual_send_buffer = esp32_send_binary_fake.arg1_val;
    uint16_t actual_send_length = esp32_send_binary_fake.arg2_val;

    TEST_ASSERT_EQUAL(ACK, packet_create_status_fake.arg1_val);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_send_buffer, client.send_buffer, expected_send_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_send_buffer, actual_send_buffer, expected_send_length);
    TEST_ASSERT_EQUAL_UINT16(expected_send_length, client.send_length);
    TEST_ASSERT_EQUAL_UINT16(expected_send_length, actual_send_length);
}

void GIVEN_SOCKET_PROCESSING_RECEIVED_PACKET_state_WHEN_socket_tick_called_AND_client_last_received_sequence_number_does_not_match_packet_sequence_number_AND_esp_send_rejected_THEN_state_transitions_to_SOCKET_IDLE()
{
    client.connection_state = SOCKET_CONNECTED;
    client.state = SOCKET_PROCESSING_RECEIVED_PACKET;
    client.last_received_sequence_number = 3;
    client.last_send_sequence_number = 4;
    client.sequence_number = 5;

    client.received_packet.type = DATA;
    client.received_packet.sequence_number = 4;
    
    packet_verify_crc_fake.return_val = true;
    packet_create_status_fake.custom_fake = status_packet_create;
    packet_to_bytes_fake.custom_fake = status_packet_to_bytes;
    esp32_send_binary_fake.return_val = ESP32_TASK_REJECTED;

    socket_tick(&client);

    TEST_ASSERT_EQUAL(client.state, SOCKET_IDLE);
    TEST_ASSERT_EQUAL(1, packet_verify_crc_fake.call_count);
    TEST_ASSERT_EQUAL(1, esp32_send_binary_fake.call_count);
    TEST_ASSERT_EQUAL(4, client.last_received_sequence_number);

    uint8_t *expected_send_buffer = mock_status_packet_bytes;
    uint16_t expected_send_length = sizeof(mock_status_packet_bytes) - 1;

    uint8_t *actual_send_buffer = esp32_send_binary_fake.arg1_val;
    uint16_t actual_send_length = esp32_send_binary_fake.arg2_val;

    TEST_ASSERT_EQUAL(ACK, packet_create_status_fake.arg1_val);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_send_buffer, client.send_buffer, expected_send_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_send_buffer, actual_send_buffer, expected_send_length);
    TEST_ASSERT_EQUAL_UINT16(expected_send_length, client.send_length);
    TEST_ASSERT_EQUAL_UINT16(expected_send_length, actual_send_length);
}
