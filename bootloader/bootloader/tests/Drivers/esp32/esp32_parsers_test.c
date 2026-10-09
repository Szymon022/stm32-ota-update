#include "unity.h"
#include "esp32_parsers.h"
#include "unity_internals.h"
#include <stdint.h>
#include <stdio.h>
#include <sys/select.h>

void setUp() {
}

void tearDown() {
}

void GIVEN_NULL_data_OR_length_less_than_8_WHEN_parse_ipd_message_called_THEN_false_returned() {
    TEST_ASSERT_FALSE(parse_ipd_message(NULL, 10, NULL, NULL, NULL, NULL));
}

void GIVEN_less_then_8_bytes_WHEN_parse_ipd_message_called_THEN_false_returned() {
    uint8_t data[] = {'a', 'b', 'c', 'd', 'e', 'f', 'g'};
    TEST_ASSERT_FALSE(parse_ipd_message(data, sizeof(data) - 1, NULL, NULL, NULL, NULL));
}

void GIVEN_bytes_without_IPD_head_WHEN_parse_ipd_message_called_THEN_returns_false() {
    uint8_t data[] = "IPD,4:cafe";
    TEST_ASSERT_FALSE(parse_ipd_message(data, sizeof(data) - 1, NULL, NULL, NULL, NULL));
}

void GIVEN_error_message_WHEN_parse_ipd_message_called_THEN_returns_false() {
    uint8_t data[] = "ERROR\r\n";
    TEST_ASSERT_FALSE(parse_ipd_message(data, sizeof(data) - 1, NULL, NULL, NULL, NULL));
}

void WHEN_parse_ipd_message_called_AND_contains_non_digit_chars_at_length_THEN_returns_false() {
    uint8_t data[] = "+IPD,5a:cafea";
    TEST_ASSERT_FALSE(parse_ipd_message(data, sizeof(data) - 1, NULL, NULL, NULL, NULL));
}

void WHEN_parse_ipd_message_called_AND_nothing_after_collon_THEN_returns_false() {
    uint8_t data[] = "+IPD,5:";
    TEST_ASSERT_FALSE(parse_ipd_message(data, sizeof(data) - 1, NULL, NULL, NULL, NULL));
}

void WHEN_parse_ipd_message_called_AND_no_colon_THEN_returns_false() {
    uint8_t data[] = "+IPD,5";
    TEST_ASSERT_FALSE(parse_ipd_message(data, sizeof(data) - 1, NULL, NULL, NULL, NULL));
}

void GIVEN_not_enough_bytes_after_colon_WHEN_parse_ipd_message_called_THEN_false_returned() {
    uint8_t data[] = "+IPD,5:1234";
    TEST_ASSERT_FALSE(parse_ipd_message(data, sizeof(data) - 1, NULL, NULL, NULL, NULL));
    
}

void GIVEN_more_bytes_than_length_WHEN_parse_ipd_message_called_THEN_ipd_parsed() {
    uint8_t data[] = "+IPD,1:1234";
    uint8_t expected_payload[] = {'1'};

    uint8_t *actual_payload;
    uint16_t actual_length;

    uint8_t *ipd_start;
    uint16_t ipd_length;

    TEST_ASSERT_TRUE(parse_ipd_message(data, sizeof(data) - 1, &actual_payload, &actual_length, &ipd_start, &ipd_length));
    TEST_ASSERT_EQUAL_UINT16(sizeof(expected_payload), actual_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_payload, actual_payload, actual_length);
    TEST_ASSERT_EQUAL_PTR(&data[0], ipd_start);
    TEST_ASSERT_EQUAL_UINT16(8, ipd_length);
}

void GIVEN_bytes_equal_to_length_WHEN_parse_ipd_message_called_THEN_ipd_parsed() {
    uint8_t data[] = "+IPD,5:12345";
    uint8_t expected_payload[] = {'1', '2', '3', '4', '5'};

    uint8_t *actual_payload;
    uint16_t actual_length;

    uint8_t *ipd_start;
    uint16_t ipd_length;

    TEST_ASSERT_TRUE(parse_ipd_message(data, sizeof(data) - 1, &actual_payload, &actual_length, &ipd_start, &ipd_length));
    TEST_ASSERT_EQUAL_UINT16(sizeof(expected_payload), actual_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_payload, actual_payload, actual_length);
    TEST_ASSERT_EQUAL_PTR(&data[0], ipd_start);
    TEST_ASSERT_EQUAL_UINT16(12, ipd_length);
}

void GIVEN_ipd_prefixed_with_garbage_WHEN_parse_ipd_message_called_THEN_ipd_parsed() {
    uint8_t data[] = "\r\nadsfdfa+IPD,5:12345";
    uint8_t expected_payload[] = {'1', '2', '3', '4', '5'};

    uint8_t *actual_payload;
    uint16_t actual_length;
    uint8_t *ipd_start;
    uint16_t ipd_length;

    TEST_ASSERT_TRUE(parse_ipd_message(data, sizeof(data) - 1, &actual_payload, &actual_length, &ipd_start, &ipd_length));
    TEST_ASSERT_EQUAL_UINT16(sizeof(expected_payload), actual_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_payload, actual_payload, actual_length);
    TEST_ASSERT_EQUAL_PTR(&data[9], ipd_start);
    TEST_ASSERT_EQUAL_UINT16(12, ipd_length);
}

void GIVEN_prefixed_bytes_with_invalid_head_WHEN_parse_ipd_message_called_THEN_false_returned() {
    uint8_t data[] = "\r\nadsfdfa+IPD5:12345";
    TEST_ASSERT_FALSE(parse_ipd_message(data, sizeof(data) - 1, NULL, NULL, NULL, NULL));
}

void GIVEN_multiple_valid_ipd_message_prefixed_with_status_messages_WHEN_parse_ipd_called_THEN_ipd_start_AND_ipd_length_of_first_ipd_returned()
{
    uint8_t data[] = "OK\r\nSEND OK\r\n+IPD,8:cafecafe+IPD,23:aaaaaaaaaabbbbbbbbbb123";

    uint8_t *ipd_start;
    uint16_t ipd_length;

    TEST_ASSERT_TRUE(parse_ipd_message(data, sizeof(data) - 1, NULL, NULL, &ipd_start, &ipd_length));
    TEST_ASSERT_EQUAL_PTR(&data[13], ipd_start);
    TEST_ASSERT_EQUAL_UINT16(15, ipd_length);
}

void GIVEN_ipd_message_with_ACK_packet_WHEN_parse_ipd_message_called_THEN_ipd_start_and_ipd_length_returned()
{
    uint8_t rx_bytes[] = {
        // --- 1. The AT header (7 bytes) ---
        '+', 'I', 'P', 'D', ',', '8', ':', 

        // --- 2. The Binary Packet (8 bytes) ---
        0x55, 0xAA, // Magic number: 43605 (0xAA55)
        0x00,       // Packet Type: ACK (enum value 0)   <-- strstr STOPS HERE
        0x00,       // Sequence Number: 0
        0x00, 0x00, // Length: 0
        0x4F, 0x51, // CRC: 20815 (0x514F)

        // --- 3. The Target AT String (9 bytes) ---
        'S', 'E', 'N', 'D', ' ', 'O', 'K', '\r', '\n'
    };

    uint8_t *bytes;
    uint16_t payload_length;
    uint8_t *ipd_start;
    uint16_t ipd_length;
    TEST_ASSERT_TRUE(parse_ipd_message(rx_bytes, sizeof(rx_bytes), &bytes, &payload_length, &ipd_start, &ipd_length));

    uint8_t expected_data[] = { 0x55, 0xaa, 0x00, 0x00, 0x00, 0x00, 0x4f, 0x51 };
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_data, bytes, payload_length);
    TEST_ASSERT_EQUAL_UINT16(8, payload_length);
    TEST_ASSERT_EQUAL_PTR(&rx_bytes[0], ipd_start);
    TEST_ASSERT_EQUAL_UINT16(15, ipd_length);
}

void GIVEN_ipd_message_with_ACK_packet_AND_PREFIX_WHEN_parse_ipd_message_called_THEN_ipd_start_idx_AND_ipd_length_AND_ipd_msg_length_returned()
{
    uint8_t rx_bytes[] = {
        'a', 'a',
        'a', 'a',
        'a', 'a',
        // --- 1. The AT header (7 bytes) ---
        '+', 'I', 'P', 'D', ',', '8', ':', 

        // --- 2. The Binary Packet (8 bytes) ---
        0x55, 0xAA, // Magic number: 43605 (0xAA55)
        0x00,       // Packet Type: ACK (enum value 0)   <-- strstr STOPS HERE
        0x00,       // Sequence Number: 0
        0x00, 0x00, // Length: 0
        0x4F, 0x51, // CRC: 20815 (0x514F)

        // --- 3. The Target AT String (9 bytes) ---
        'S', 'E', 'N', 'D', ' ', 'O', 'K', '\r', '\n'
    };

    uint8_t *bytes;
    uint16_t payload_length;
    uint8_t *ipd_start;
    uint16_t ipd_length;

    TEST_ASSERT_TRUE(parse_ipd_message(rx_bytes, sizeof(rx_bytes) - 1, &bytes, &payload_length, &ipd_start, &ipd_length));

    uint8_t expected_data[] = { 0x55, 0xaa, 0x00, 0x00, 0x00, 0x00, 0x4f, 0x51 };
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_data, bytes, payload_length);
    TEST_ASSERT_EQUAL_UINT16(8, payload_length);
    TEST_ASSERT_EQUAL_PTR(&rx_bytes[6], ipd_start);
    TEST_ASSERT_EQUAL_UINT8(15, ipd_length);
}

void GIVEN_NULL_data_WHEN_parse_at_status_called_THEN_false_returned()
{
    AtStatus status;
    TEST_ASSERT_FALSE(parse_at_status(NULL, 10, &status, NULL));
}

void GIVEN_status_WHEN_parse_at_status_called_THEN_true_returned()
{
    uint8_t data[] = "OK\r\n";
    
    AtStatus status;
    uint16_t msg_length;

    TEST_ASSERT_TRUE(parse_at_status(data, sizeof(data), &status, &msg_length));
    TEST_ASSERT_EQUAL(AT_OK, status);
    TEST_ASSERT_EQUAL(4, msg_length);

    uint8_t data2[] = "ERROR\r\n";

    TEST_ASSERT_TRUE(parse_at_status(data2, sizeof(data2), &status, &msg_length));
    TEST_ASSERT_EQUAL(AT_ERROR, status);
    TEST_ASSERT_EQUAL(7, msg_length);
}

void GIVEN_prefixed_status_WHEN_parse_at_status_called_THEN_true_AND_status_AND_whole_msg_length_returned()
{
    uint8_t data[] = "+IPD,0:OK\r\n";
    AtStatus status;
    uint16_t msg_length;

    TEST_ASSERT_TRUE(parse_at_status(data, sizeof(data), &status, &msg_length));
    TEST_ASSERT_EQUAL(AT_OK, status);
    TEST_ASSERT_EQUAL(11, msg_length);

    uint8_t data2[] = "+IPD,0:ERROR\r\n";

    TEST_ASSERT_TRUE(parse_at_status(data2, sizeof(data2), &status, &msg_length));
    TEST_ASSERT_EQUAL(AT_ERROR, status);
    TEST_ASSERT_EQUAL(14, msg_length);
}

void GIVEN_multiple_statuses_WHEN_parse_at_status_called_THEN_true_returned_AND_statuses_are_parsed_in_order()
{
    uint8_t data[] = "+IPD,0:ERROR\r\nOK\r\n";
    AtStatus status;
    uint16_t msg_length;

    TEST_ASSERT_TRUE(parse_at_status(data, sizeof(data), &status, &msg_length));
    TEST_ASSERT_EQUAL(AT_OK, status);
    TEST_ASSERT_EQUAL(18, msg_length);
}

void WHEN_parse_at_status_called_AND_no_status_found_THEN_false_returned()
{
    uint8_t data[] = "+IPD,0";
    AtStatus status;

    TEST_ASSERT_FALSE(parse_at_status(data, sizeof(data), &status, NULL));
}

void GIVEN_NULL_data_WHEN_parse_prompt_status_called_THEN_false_returned()
{
    uint8_t *data = NULL;
    AtStatus status;

    TEST_ASSERT_FALSE(parse_prompt_status(data, 10, &status, NULL));
}

void GIVEN_prompt_status_WHEN_parse_prompt_status_called_THEN_true_returned()
{
    uint8_t data[] = "OK\r\n\r\n>";
    AtStatus status;
    uint16_t msg_length;

    TEST_ASSERT_TRUE(parse_prompt_status(data, sizeof(data), &status, &msg_length));
    TEST_ASSERT_EQUAL(AT_OK, status);
    TEST_ASSERT_EQUAL(7, msg_length);
}

void GIVEN_prefixed_prompt_status_WHEN_parse_prompt_status_called_THEN_true_returned()
{
    uint8_t data[] = "absdcOK\r\n\r\n>";
    AtStatus status;
    uint16_t msg_length;

    TEST_ASSERT_TRUE(parse_prompt_status(data, sizeof(data), &status, &msg_length));
    TEST_ASSERT_EQUAL(AT_OK, status);
    TEST_ASSERT_EQUAL(12, msg_length);
}

void GIVEN_error_status_WHEN_parse_prompt_status_called_THEN_false_returned()
{
    uint8_t data[] = "+IPD,0:ERROR\r\n";
    AtStatus status;
    uint16_t msg_length;

    TEST_ASSERT_TRUE(parse_prompt_status(data, sizeof(data), &status, &msg_length));
    TEST_ASSERT_EQUAL(AT_ERROR, status);
    TEST_ASSERT_EQUAL(14, msg_length);
}

void WHEN_parse_prompt_status_called_THEN_true_returned_AND_statuses_parsed_in_order()
{
    uint8_t data[] = "+IPD,0:OK\r\n\r\n>ERROR\r\n";
    AtStatus status;
    uint16_t msg_length;

    TEST_ASSERT_TRUE(parse_prompt_status(data, sizeof(data), &status, &msg_length));
    TEST_ASSERT_EQUAL(AT_OK, status);
    TEST_ASSERT_EQUAL(14, msg_length);
}

void GIVEN_data_NULL_OR_length_0_WHEN_parse_network_status_called_THEN_false_returned()
{
    TEST_ASSERT_FALSE(parse_network_event(NULL, 10, NULL, NULL, NULL)); 

    uint8_t data[] = "abcd";
    TEST_ASSERT_FALSE(parse_network_event(data, 0, NULL, NULL, NULL)); 
}

void GIVEN_got_ip_msg_WHEN_parse_network_status_called_THEN_true_returned()
{
    uint8_t bytes[] = "asdfWIFI GOT IP\r\nadsfasdf";
    uint16_t length = sizeof(bytes) - 1;

    AtNetworkEvent event;
    uint8_t *msg_start;
    uint16_t msg_length;

    TEST_ASSERT_TRUE(parse_network_event(bytes, length, &event, &msg_start, &msg_length));
    TEST_ASSERT_EQUAL(AT_WIFI_GOT_IP, event);
    TEST_ASSERT_EQUAL_PTR(&bytes[4], msg_start);
    TEST_ASSERT_EQUAL(13, msg_length);
}

void GIVEN_wifi_disconnect_msg_WHEN_parse_network_status_called_THEN_true_returned()
{
    uint8_t bytes[] = "asdfWIFI DISCONNECT\r\nadsfasdf";
    uint16_t length = sizeof(bytes) - 1;

    AtNetworkEvent event;
    uint8_t *msg_start;
    uint16_t msg_length;

    TEST_ASSERT_TRUE(parse_network_event(bytes, length, &event, &msg_start, &msg_length));
    TEST_ASSERT_EQUAL(AT_WIFI_DISCONNECT, event);
    TEST_ASSERT_EQUAL_PTR(&bytes[4], msg_start);
    TEST_ASSERT_EQUAL(17, msg_length);
}

void GIVEN_wifi_connected_msg_WHEN_parse_network_status_called_THEN_true_returned()
{
    uint8_t bytes[] = "asdfWIFI CONNECTED\r\nadsfasdf";
    uint16_t length = sizeof(bytes) - 1;

    AtNetworkEvent event;
    uint8_t *msg_start;
    uint16_t msg_length;

    TEST_ASSERT_TRUE(parse_network_event(bytes, length, &event, &msg_start, &msg_length));
    TEST_ASSERT_EQUAL(AT_WIFI_CONNECTED, event);
    TEST_ASSERT_EQUAL_PTR(&bytes[4], msg_start);
    TEST_ASSERT_EQUAL(16, msg_length);
}

void GIVEN_tcp_connected_msg_WHEN_parse_network_status_called_THEN_true_returned()
{
    uint8_t bytes[] = "asdfCONNECT\r\nadsfasdf";
    uint16_t length = sizeof(bytes) - 1;

    AtNetworkEvent event;
    uint8_t *msg_start;
    uint16_t msg_length;

    TEST_ASSERT_TRUE(parse_network_event(bytes, length, &event, &msg_start, &msg_length));
    TEST_ASSERT_EQUAL(AT_TCP_CONNECTED, event);
    TEST_ASSERT_EQUAL_PTR(&bytes[4], msg_start);
    TEST_ASSERT_EQUAL(9, msg_length);
}

void GIVEN_tcp_closed_msg_WHEN_parse_network_status_called_THEN_true_returned()
{
    uint8_t bytes[] = "asdfCLOSED\r\nadsfasdf";
    uint16_t length = sizeof(bytes) - 1;

    AtNetworkEvent event;
    uint8_t *msg_start;
    uint16_t msg_length;

    TEST_ASSERT_TRUE(parse_network_event(bytes, length, &event, &msg_start, &msg_length));
    TEST_ASSERT_EQUAL(AT_TCP_CLOSED, event);
    TEST_ASSERT_EQUAL_PTR(&bytes[4], msg_start);
    TEST_ASSERT_EQUAL(8, msg_length);
}

void GIVEN_unknown_msg_WHEN_parse_network_status_called_THEN_false_returned()
{
    uint8_t bytes[] = "asdfTCPDISCONNECTED\r\nadsfasdf";
    uint16_t length = sizeof(bytes) - 1;

    AtNetworkEvent event;
    uint8_t *msg_start;
    uint16_t msg_length;

    TEST_ASSERT_FALSE(parse_network_event(bytes, length, &event, &msg_start, &msg_length));
}

void GIVEN_NULL_bytes_OR_0_length_WHEN_parse_bin_send_status_called_THEN_false_returned()
{
    TEST_ASSERT_FALSE(parse_bin_send_status(NULL, 10, NULL, NULL));
    uint8_t data[] = "abcd";
    TEST_ASSERT_FALSE(parse_bin_send_status(data, 0, NULL, NULL));
}

void GIVEN_error_msg_WHEN_parse_bin_send_status_called_THEN_true_returned()
{
    uint8_t bytes[] = "asdfERROR\r\nadsfasdf";
    uint16_t length = sizeof(bytes) - 1;

    AtStatus status;
    uint16_t response_length;

    TEST_ASSERT_TRUE(parse_bin_send_status(bytes, length, &status, &response_length));
    TEST_ASSERT_EQUAL(11, response_length);
    TEST_ASSERT_EQUAL(AT_ERROR, status);
}

void GIVEN_send_ok_msg_WHEN_parse_bin_send_status_called_THEN_true_returned()
{
    uint8_t bytes[] = "asdfSEND OK\r\nadsfasdf";
    uint16_t length = sizeof(bytes) - 1;

    AtStatus status;
    uint16_t response_length;

    TEST_ASSERT_TRUE(parse_bin_send_status(bytes, length, &status, &response_length));
    TEST_ASSERT_EQUAL(13, response_length);
    TEST_ASSERT_EQUAL(AT_OK, status);
}

void GIVEN_unknown_msg_WHEN_parse_bin_send_status_called_THEN_false_returned()
{
    uint8_t bytes[] = "asdfRECEIVED 8 bytes\r\nadsfasdf";
    uint16_t length = sizeof(bytes) - 1;

    AtStatus status;
    uint16_t response_length;

    TEST_ASSERT_FALSE(parse_bin_send_status(bytes, length, &status, &response_length));
}

int main() {
    UNITY_BEGIN();

    printf("[parse_ipd_message()]----------------------------------------\n");
    RUN_TEST(GIVEN_NULL_data_OR_length_less_than_8_WHEN_parse_ipd_message_called_THEN_false_returned);
    RUN_TEST(GIVEN_less_then_8_bytes_WHEN_parse_ipd_message_called_THEN_false_returned);
    RUN_TEST(GIVEN_bytes_without_IPD_head_WHEN_parse_ipd_message_called_THEN_returns_false);
    RUN_TEST(GIVEN_error_message_WHEN_parse_ipd_message_called_THEN_returns_false);
    RUN_TEST(WHEN_parse_ipd_message_called_AND_contains_non_digit_chars_at_length_THEN_returns_false);
    RUN_TEST(WHEN_parse_ipd_message_called_AND_nothing_after_collon_THEN_returns_false);
    RUN_TEST(WHEN_parse_ipd_message_called_AND_no_colon_THEN_returns_false);
    RUN_TEST(GIVEN_not_enough_bytes_after_colon_WHEN_parse_ipd_message_called_THEN_false_returned);
    RUN_TEST(GIVEN_more_bytes_than_length_WHEN_parse_ipd_message_called_THEN_ipd_parsed);
    RUN_TEST(GIVEN_bytes_equal_to_length_WHEN_parse_ipd_message_called_THEN_ipd_parsed);
    RUN_TEST(GIVEN_ipd_prefixed_with_garbage_WHEN_parse_ipd_message_called_THEN_ipd_parsed);
    RUN_TEST(GIVEN_prefixed_bytes_with_invalid_head_WHEN_parse_ipd_message_called_THEN_false_returned);

    RUN_TEST(GIVEN_ipd_message_with_ACK_packet_WHEN_parse_ipd_message_called_THEN_ipd_start_and_ipd_length_returned);
    RUN_TEST(GIVEN_multiple_valid_ipd_message_prefixed_with_status_messages_WHEN_parse_ipd_called_THEN_ipd_start_AND_ipd_length_of_first_ipd_returned);
    RUN_TEST(GIVEN_multiple_valid_ipd_message_prefixed_with_status_messages_WHEN_parse_ipd_called_THEN_ipd_start_AND_ipd_length_of_first_ipd_returned);

    RUN_TEST(GIVEN_ipd_message_with_ACK_packet_AND_PREFIX_WHEN_parse_ipd_message_called_THEN_ipd_start_idx_AND_ipd_length_AND_ipd_msg_length_returned);

    printf("\n");

    printf("[parse_at_status()]----------------------------------------\n");
    RUN_TEST(GIVEN_NULL_data_WHEN_parse_at_status_called_THEN_false_returned);
    RUN_TEST(GIVEN_status_WHEN_parse_at_status_called_THEN_true_returned);
    RUN_TEST(GIVEN_prefixed_status_WHEN_parse_at_status_called_THEN_true_AND_status_AND_whole_msg_length_returned);
    RUN_TEST(GIVEN_multiple_statuses_WHEN_parse_at_status_called_THEN_true_returned_AND_statuses_are_parsed_in_order);
    RUN_TEST(WHEN_parse_at_status_called_AND_no_status_found_THEN_false_returned);
    printf("\n");

    printf("[parse_prompt_status()]------------------------------------\n");
    RUN_TEST(GIVEN_NULL_data_WHEN_parse_prompt_status_called_THEN_false_returned);
    RUN_TEST(GIVEN_prompt_status_WHEN_parse_prompt_status_called_THEN_true_returned);
    RUN_TEST(GIVEN_prefixed_prompt_status_WHEN_parse_prompt_status_called_THEN_true_returned);
    RUN_TEST(GIVEN_error_status_WHEN_parse_prompt_status_called_THEN_false_returned);
    RUN_TEST(WHEN_parse_prompt_status_called_THEN_true_returned_AND_statuses_parsed_in_order);
    printf("\n");

    printf("[parse_network_event()]------------------------------------\n");
    RUN_TEST(GIVEN_data_NULL_OR_length_0_WHEN_parse_network_status_called_THEN_false_returned);
    RUN_TEST(GIVEN_got_ip_msg_WHEN_parse_network_status_called_THEN_true_returned);
    RUN_TEST(GIVEN_wifi_disconnect_msg_WHEN_parse_network_status_called_THEN_true_returned);
    RUN_TEST(GIVEN_wifi_connected_msg_WHEN_parse_network_status_called_THEN_true_returned);
    RUN_TEST(GIVEN_tcp_connected_msg_WHEN_parse_network_status_called_THEN_true_returned);
    RUN_TEST(GIVEN_tcp_closed_msg_WHEN_parse_network_status_called_THEN_true_returned);
    RUN_TEST(GIVEN_unknown_msg_WHEN_parse_network_status_called_THEN_false_returned);
    printf("\n");

    printf("[parse_bin_send_status()]------------------------------------\n");
    RUN_TEST(GIVEN_NULL_bytes_OR_0_length_WHEN_parse_bin_send_status_called_THEN_false_returned);
    RUN_TEST(GIVEN_error_msg_WHEN_parse_bin_send_status_called_THEN_true_returned);
    RUN_TEST(GIVEN_send_ok_msg_WHEN_parse_bin_send_status_called_THEN_true_returned);
    RUN_TEST(GIVEN_unknown_msg_WHEN_parse_bin_send_status_called_THEN_false_returned);
    printf("\n");

    return UNITY_END();
}
