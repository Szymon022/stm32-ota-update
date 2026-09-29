#include "unity.h"
#include "esp32_parsers.h"
#include "unity_internals.h"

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

int main() {
    UNITY_BEGIN();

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

    RUN_TEST(GIVEN_valid_ipd_message_WHEN_parse_ipd_called_THEN_ipd_start_idx_AND_ipd_length_returned);
    RUN_TEST(GIVEN_multiple_valid_ipd_message_WHEN_parse_ipd_called_THEN_ipd_start_idx_AND_ipd_length_of_first_ipd_returned);
    RUN_TEST(GIVEN_multiple_valid_ipd_message_prefixed_with_status_messages_WHEN_parse_ipd_called_THEN_ipd_start_idx_AND_ipd_length_of_first_ipd_returned);

    return UNITY_END();
}
