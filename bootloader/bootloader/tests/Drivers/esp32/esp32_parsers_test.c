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

void GIVEN_NULL_data_WHEN_parse_ready_status_called_THEN_false_returned()
{
    TEST_ASSERT_FALSE(parse_ready_status(NULL, 10));
}

void GIVEN_data_with_ready_WHEN_parse_ready_status_called_THEN_true_turned()
{
    uint8_t data[] = "ready\r\n";
    TEST_ASSERT_TRUE(parse_ready_status(data, sizeof(data)));

    uint8_t data2[] = "ERROR\r\n";
    TEST_ASSERT_FALSE(parse_ready_status(data2, sizeof(data2)));
}

void GIVEN_prefixed_data_with_ready_WHEN_parse_ready_status_called_THEN_true_turned()
{
    uint8_t data[] = "prefixed\r\nready\r\n";
    TEST_ASSERT_TRUE(parse_ready_status(data, sizeof(data)));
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

    printf("[parse_ready_status()]-------------------------------------\n");
    RUN_TEST(GIVEN_NULL_data_WHEN_parse_ready_status_called_THEN_false_returned);
    RUN_TEST(GIVEN_data_with_ready_WHEN_parse_ready_status_called_THEN_true_turned);
    RUN_TEST(GIVEN_prefixed_data_with_ready_WHEN_parse_ready_status_called_THEN_true_turned);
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
