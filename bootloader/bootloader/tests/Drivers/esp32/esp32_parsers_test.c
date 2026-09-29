#include "serial_modem.h"
#include "unity.h"
#include "esp32_parsers.h"
#include "unity_internals.h"
#include <stdint.h>
#include <stdio.h>

void setUp() {
}

void tearDown() {
}

void parse_ipd_message_returns_false_if_data_null() {
    TEST_ASSERT_FALSE(parse_ipd_message(NULL, 10, NULL, NULL, NULL, NULL));
}

void parse_ipd_message_returns_false_if_length_less_than_8() {
    uint8_t data[] = "1234";
    TEST_ASSERT_FALSE(parse_ipd_message(data, 4, NULL, NULL, NULL, NULL));
}

void parse_ipd_message_returns_false_if_data_does_not_have_ipd_head() {
    uint8_t data[] = "IPD,4:cafe";
    TEST_ASSERT_FALSE(parse_ipd_message(data, sizeof(data) - 1, NULL, NULL, NULL, NULL));
}

void parse_ipd_message_returns_false_if_is_error_message() {
    uint8_t data[] = "ERROR\r\n";
    TEST_ASSERT_FALSE(parse_ipd_message(data, sizeof(data) - 1, NULL, NULL, NULL, NULL));
}

void parse_ipd_message_returns_false_if_contains_non_digit_chars_at_length() {
    uint8_t data[] = "+IPD,5a:cafea";
    TEST_ASSERT_FALSE(parse_ipd_message(data, sizeof(data) - 1, NULL, NULL, NULL, NULL));
}

void parse_ipd_message_returns_false_if_nothing_after_colon() {
    uint8_t data[] = "+IPD,5:";
    TEST_ASSERT_FALSE(parse_ipd_message(data, sizeof(data) - 1, NULL, NULL, NULL, NULL));
}

void parse_ipd_message_returns_false_if_no_colon() {
    uint8_t data[] = "+IPD,5";
    TEST_ASSERT_FALSE(parse_ipd_message(data, sizeof(data) - 1, NULL, NULL, NULL, NULL));
}

void parse_ipd_message_returns_false_if_not_enough_bytes_after_colon() {
    uint8_t data[] = "+IPD,5:1234";
    TEST_ASSERT_FALSE(parse_ipd_message(data, sizeof(data) - 1, NULL, NULL, NULL, NULL));
}

void parse_ipd_message_returns_true_if_bytes_amount_more_then_length() {
    uint8_t data[] = "+IPD,1:1234";
    TEST_ASSERT_TRUE(parse_ipd_message(data, sizeof(data) - 1, NULL, NULL, NULL, NULL));
}

void parse_ipd_message_returns_true_if_multiple_bytes_present() {
    uint8_t data[] = "+IPD,5:12345";
    TEST_ASSERT_TRUE(parse_ipd_message(data, sizeof(data) - 1, NULL, NULL, NULL, NULL));
}

void parse_ipd_message_returns_true_if_ipd_message_prepended_by_random_bytes() {
    uint8_t data[] = "\r\nadsfdfa+IPD,5:12345";
    TEST_ASSERT_TRUE(parse_ipd_message(data, sizeof(data) - 1, NULL, NULL, NULL, NULL));
}

void parse_ipd_message_returns_false_if_ipd_message_prepended_by_random_bytes_and_invalid_head() {
    uint8_t data[] = "\r\nadsfdfa+IPD5:12345";
    TEST_ASSERT_FALSE(parse_ipd_message(data, sizeof(data) - 1, NULL, NULL, NULL, NULL));
}

void parse_ipd_message_returns_true_if_single_bytes_present() {
    uint8_t data[] = "+IPD,1:a";
    TEST_ASSERT_TRUE(parse_ipd_message(data, sizeof(data) - 1, NULL, NULL, NULL, NULL));
}

void parse_ipd_message_returns_parsed_length() {
    uint8_t data[] = "+IPD,23:aaaaaaaaaabbbbbbbbbb123";

    uint16_t length;
    uint16_t ipd_start_idx;
    uint16_t ipd_length;

    TEST_ASSERT_TRUE(parse_ipd_message(data, sizeof(data) - 1, NULL, &length, &ipd_start_idx, &ipd_length));
    TEST_ASSERT_EQUAL_UINT16(23, length);
}

void parse_ipd_message_returns_parsed_bytes() {
    uint8_t data[] = "+IPD,23:aaaaaaaaaabbbbbbbbbb123";

    uint8_t *bytes = NULL;
    TEST_ASSERT_TRUE(parse_ipd_message(data, sizeof(data) - 1, &bytes, NULL, NULL, NULL));

    uint8_t expected[] = "aaaaaaaaaabbbbbbbbbb123";

    TEST_ASSERT_UINT8_ARRAY_WITHIN(0, expected, bytes, sizeof(expected) - 1);
}

void GIVEN_valid_ipd_message_WHEN_parse_ipd_called_THEN_ipd_start_idx_AND_ipd_length_returned()
{
    uint8_t data[] = "+IPD,23:aaaaaaaaaabbbbbbbbbb123";

    uint16_t ipd_start_idx;
    uint16_t ipd_length;

    TEST_ASSERT_TRUE(parse_ipd_message(data, sizeof(data) - 1, NULL, NULL, &ipd_start_idx, &ipd_length));
    TEST_ASSERT_EQUAL_UINT16(0, ipd_start_idx);
    TEST_ASSERT_EQUAL_UINT16(31, ipd_length);
}

void GIVEN_multiple_valid_ipd_message_WHEN_parse_ipd_called_THEN_ipd_start_idx_AND_ipd_length_of_first_ipd_returned()
{
    uint8_t data[] = "+IPD,8:cafecafe+IPD,23:aaaaaaaaaabbbbbbbbbb123";

    uint16_t ipd_start_idx;
    uint16_t ipd_length;

    TEST_ASSERT_TRUE(parse_ipd_message(data, sizeof(data) - 1, NULL, NULL, &ipd_start_idx, &ipd_length));
    TEST_ASSERT_EQUAL_UINT16(0, ipd_start_idx);
    TEST_ASSERT_EQUAL_UINT16(15, ipd_length);
}

void GIVEN_multiple_valid_ipd_message_prefixed_with_status_messages_WHEN_parse_ipd_called_THEN_ipd_start_idx_AND_ipd_length_of_first_ipd_returned()
{
    uint8_t data[] = "OK\r\nSEND OK\r\n+IPD,8:cafecafe+IPD,23:aaaaaaaaaabbbbbbbbbb123";

    uint16_t ipd_start_idx;
    uint16_t ipd_length;

    TEST_ASSERT_TRUE(parse_ipd_message(data, sizeof(data) - 1, NULL, NULL, &ipd_start_idx, &ipd_length));
    TEST_ASSERT_EQUAL_UINT16(13, ipd_start_idx);
    TEST_ASSERT_EQUAL_UINT16(15, ipd_length);
}

void GIVEN_ipd_message_with_ACK_packet_WHEN_parse_ipd_called_THEN_ipd_start_idx_and_ipd_length_returned()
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

    uint16_t ipd_start_idx;
    uint16_t ipd_length;

    uint8_t *bytes;
    uint16_t payload_length;
    TEST_ASSERT_TRUE(parse_ipd_message(rx_bytes, sizeof(rx_bytes), &bytes, &payload_length, &ipd_start_idx, &ipd_length));

    TEST_ASSERT_EQUAL_UINT16(0, ipd_start_idx);
    TEST_ASSERT_EQUAL_UINT16(15, ipd_length);
    uint8_t expected_data[] = { 0x55, 0xaa, 0x00, 0x00, 0x00, 0x00, 0x4f, 0x51 };
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_data, bytes, payload_length);
    TEST_ASSERT_EQUAL_UINT16(8, payload_length);
}

void GIVEN_NULL_data_WHEN_parse_at_status_called_THEN_false_returned()
{
    SerialModemResponseStatus status;
    uint16_t msg_start_idx, msg_length;
    TEST_ASSERT_FALSE(parse_at_response_status(NULL, 10, &status, &msg_start_idx, &msg_length));
}

void GIVEN_status_WHEN_parse_at_status_called_THEN_true_returned()
{
    uint8_t data[] = "OK\r\n";
    SerialModemResponseStatus status;
    uint16_t msg_start_idx, msg_length;

    TEST_ASSERT_TRUE(parse_at_response_status(data, sizeof(data), &status, &msg_start_idx, &msg_length));
    TEST_ASSERT_EQUAL(SERIAL_MODEM_RESPONSE_OK, status);
    TEST_ASSERT_EQUAL_UINT16(0, msg_start_idx);
    TEST_ASSERT_EQUAL_UINT16(4, msg_length);

    uint8_t data2[] = "ERROR\r\n";

    TEST_ASSERT_TRUE(parse_at_response_status(data2, sizeof(data2), &status, &msg_start_idx, &msg_length));
    TEST_ASSERT_EQUAL(SERIAL_MODEM_RESPONSE_ERROR, status);
    TEST_ASSERT_EQUAL_UINT16(0, msg_start_idx);
    TEST_ASSERT_EQUAL_UINT16(7, msg_length);
}

void GIVEN_prefixed_status_WHEN_parse_at_status_called_THEN_true_AND_status_returned()
{
    uint8_t data[] = "+IPD,0:OK\r\n";
    SerialModemResponseStatus status;
    uint16_t msg_start_idx, msg_length;

    TEST_ASSERT_TRUE(parse_at_response_status(data, sizeof(data), &status, &msg_start_idx, &msg_length));
    TEST_ASSERT_EQUAL(SERIAL_MODEM_RESPONSE_OK, status);
    TEST_ASSERT_EQUAL_UINT16(7, msg_start_idx);
    TEST_ASSERT_EQUAL_UINT16(4, msg_length);

    uint8_t data2[] = "+IPD,0:ERROR\r\n";

    TEST_ASSERT_TRUE(parse_at_response_status(data2, sizeof(data2), &status, &msg_start_idx, &msg_length));
    TEST_ASSERT_EQUAL(SERIAL_MODEM_RESPONSE_ERROR, status);
    TEST_ASSERT_EQUAL_UINT16(7, msg_start_idx);
    TEST_ASSERT_EQUAL_UINT16(7, msg_length);
}

void GIVEN_multiple_statuses_WHEN_parse_at_status_called_THEN_true_returned_AND_statuses_are_parsed_in_order()
{
    uint8_t data[] = "+IPD,0:ERROR\r\nOK\r\n";
    SerialModemResponseStatus status;
    uint16_t msg_start_idx, msg_length;

    TEST_ASSERT_TRUE(parse_at_response_status(data, sizeof(data), &status, &msg_start_idx, &msg_length));
    TEST_ASSERT_EQUAL(SERIAL_MODEM_RESPONSE_OK, status);
    TEST_ASSERT_EQUAL_UINT16(14, msg_start_idx);
    TEST_ASSERT_EQUAL_UINT16(4, msg_length);
}

void WHEN_parse_at_status_called_AND_no_status_found_THEN_false_returned()
{
    uint8_t data[] = "+IPD,0";
    SerialModemResponseStatus status;
    uint16_t msg_start_idx, msg_length;

    TEST_ASSERT_FALSE(parse_at_response_status(data, sizeof(data), &status, &msg_start_idx, &msg_length));
}

void GIVEN_NULL_data_WHEN_parse_prompt_status_called_THEN_false_returned()
{
    uint8_t *data = NULL;
    SerialModemResponseStatus status;
    uint16_t msg_start_idx, msg_length;

    TEST_ASSERT_FALSE(parse_prompt_status(data, 10, &status, &msg_start_idx, &msg_length));
}

void GIVEN_prompt_status_WHEN_parse_prompt_status_called_THEN_true_returned()
{
    uint8_t data[] = ">";
    SerialModemResponseStatus status;
    uint16_t msg_start_idx, msg_length;

    TEST_ASSERT_TRUE(parse_prompt_status(data, sizeof(data), &status, &msg_start_idx, &msg_length));
    TEST_ASSERT_EQUAL(SERIAL_MODEM_RESPONSE_OK, status);
    TEST_ASSERT_EQUAL_UINT16(0, msg_start_idx);
    TEST_ASSERT_EQUAL_UINT16(1, msg_length);
}

void GIVEN_prefixed_prompt_status_WHEN_parse_prompt_status_called_THEN_true_returned()
{
    uint8_t data[] = "OK\r\n>";
    SerialModemResponseStatus status;
    uint16_t msg_start_idx, msg_length;

    TEST_ASSERT_TRUE(parse_prompt_status(data, sizeof(data), &status, &msg_start_idx, &msg_length));
    TEST_ASSERT_EQUAL(SERIAL_MODEM_RESPONSE_OK, status);
    TEST_ASSERT_EQUAL_UINT16(4, msg_start_idx);
    TEST_ASSERT_EQUAL_UINT16(1, msg_length);
}

void GIVEN_error_status_WHEN_parse_prompt_status_called_THEN_false_returned()
{
    uint8_t data[] = "+IPD,0:ERROR\r\n";
    SerialModemResponseStatus status;
    uint16_t msg_start_idx, msg_length;

    TEST_ASSERT_TRUE(parse_prompt_status(data, sizeof(data), &status, &msg_start_idx, &msg_length));
    TEST_ASSERT_EQUAL(SERIAL_MODEM_RESPONSE_ERROR, status);
    TEST_ASSERT_EQUAL_UINT16(7, msg_start_idx);
    TEST_ASSERT_EQUAL_UINT16(7, msg_length);
}

void WHEN_parse_prompt_status_called_THEN_true_returned_AND_statuses_parsed_in_order()
{
    uint8_t data[] = "+IPD,0:>ERROR\r\n";
    SerialModemResponseStatus status;
    uint16_t msg_start_idx, msg_length;

    TEST_ASSERT_TRUE(parse_prompt_status(data, sizeof(data), &status, &msg_start_idx, &msg_length));
    TEST_ASSERT_EQUAL(SERIAL_MODEM_RESPONSE_OK, status);
    TEST_ASSERT_EQUAL_UINT16(7, msg_start_idx);
    TEST_ASSERT_EQUAL_UINT16(1, msg_length);
}

int main() {
    UNITY_BEGIN();

    printf("[parse_ipd_message()]----------------------------------------\n");
    RUN_TEST(parse_ipd_message_returns_false_if_data_null);
    RUN_TEST(parse_ipd_message_returns_false_if_length_less_than_8);
    RUN_TEST(parse_ipd_message_returns_false_if_data_does_not_have_ipd_head);
    RUN_TEST(parse_ipd_message_returns_false_if_is_error_message);
    RUN_TEST(parse_ipd_message_returns_false_if_contains_non_digit_chars_at_length);
    RUN_TEST(parse_ipd_message_returns_false_if_nothing_after_colon);
    RUN_TEST(parse_ipd_message_returns_false_if_no_colon);
    RUN_TEST(parse_ipd_message_returns_false_if_not_enough_bytes_after_colon);
    RUN_TEST(parse_ipd_message_returns_true_if_bytes_amount_more_then_length);
    RUN_TEST(parse_ipd_message_returns_true_if_multiple_bytes_present);
    RUN_TEST(parse_ipd_message_returns_true_if_ipd_message_prepended_by_random_bytes);
    RUN_TEST(parse_ipd_message_returns_false_if_ipd_message_prepended_by_random_bytes_and_invalid_head);
    RUN_TEST(parse_ipd_message_returns_true_if_single_bytes_present);
    RUN_TEST(parse_ipd_message_returns_parsed_length);
    RUN_TEST(parse_ipd_message_returns_parsed_bytes);

    RUN_TEST(GIVEN_ipd_message_with_ACK_packet_WHEN_parse_ipd_called_THEN_ipd_start_idx_and_ipd_length_returned);
    RUN_TEST(GIVEN_valid_ipd_message_WHEN_parse_ipd_called_THEN_ipd_start_idx_AND_ipd_length_returned);
    RUN_TEST(GIVEN_multiple_valid_ipd_message_WHEN_parse_ipd_called_THEN_ipd_start_idx_AND_ipd_length_of_first_ipd_returned);
    RUN_TEST(GIVEN_multiple_valid_ipd_message_prefixed_with_status_messages_WHEN_parse_ipd_called_THEN_ipd_start_idx_AND_ipd_length_of_first_ipd_returned);
    printf("\n");

    printf("[parse_at_status()]----------------------------------------\n");
    RUN_TEST(GIVEN_NULL_data_WHEN_parse_at_status_called_THEN_false_returned);
    RUN_TEST(GIVEN_status_WHEN_parse_at_status_called_THEN_true_returned);
    RUN_TEST(GIVEN_prefixed_status_WHEN_parse_at_status_called_THEN_true_AND_status_returned);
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

    return UNITY_END();
}
