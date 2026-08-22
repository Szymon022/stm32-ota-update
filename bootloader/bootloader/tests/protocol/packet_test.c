#include "unity.h"
#include "packet.h"

void setUp() {

}

void tearDown() {

}

void GIVEN_NULL_bytes_WHEN_packet_create_called_THEN_false_returned() {
    Packet packet;

    TEST_ASSERT_FALSE(packet_create(NULL, 0, &packet));
}

void GIVEN_NULL_packet_create_called_THEN_false_returned() {
    uint8_t *bytes = "abcdefg";

    TEST_ASSERT_FALSE(packet_create(bytes, 7, NULL));
}

void GIVEN_length_less_than_5_WHEN_packet_create_called_THEN_false_returned() {
    uint8_t *bytes = "cafe";
    TEST_ASSERT_FALSE(packet_create(bytes, 4, NULL));
}

void GIVEN_length_different_than_actual_data_length_WHEN_packet_create_called_THEN_false_returned() {
    uint16_t data_length = 1;
    uint8_t bytes[] = {
        // type
        4,
        // data length (little endian)
        data_length & 0xff,
        (data_length >> 8) & 0xff,
        // data
        0xca,
        0xfe,
        0xba,
        0xbe,
        //crc: 2 bytes
        0x12,
        0x34,
    };

    Packet packet;

    TEST_ASSERT_FALSE(packet_create(bytes, sizeof(bytes), &packet));
}

void GIVEN_valid_packet_bytes_WHEN_packet_create_called_THEN_correct_packet_is_created() {
    uint16_t data_length = 4;
    uint8_t data[] = { 0xca, 0xfe, 0xba, 0xbe };
    uint8_t bytes[] = {
        // type
        4,
        // data length (little endian)
        data_length & 0xff,
        (data_length >> 8) & 0xff,
        // data
        data[0],
        data[1],
        data[2],
        data[3],
        // crc: 2 bytes
        0x34,
        0x12,
    };

    Packet packet;

    TEST_ASSERT_TRUE(packet_create(bytes, sizeof(bytes), &packet));

    TEST_ASSERT_EQUAL_UINT8(4, packet.type);
    TEST_ASSERT_EQUAL_UINT16(4, packet.length);

    TEST_ASSERT_EQUAL_UINT8_ARRAY(data, packet.data, 4);
    TEST_ASSERT_EQUAL_UINT16(0x1234, packet.crc);
}

void GIVEN_packet_bytes_without_data_WHEN_packet_create_called_THEN_correct_packed_is_created() {
    uint16_t data_length = 0;
    uint8_t bytes[] = {
        // type
        4,
        // data length (little endian)
        data_length & 0xff,
        (data_length >> 8) & 0xff,
        // no data
        // crc: 2 bytes
        0x34,
        0x12,
    };

    Packet packet;

    TEST_ASSERT_TRUE(packet_create(bytes, sizeof(bytes), &packet));

    TEST_ASSERT_EQUAL_UINT8(4, packet.type);
    TEST_ASSERT_EQUAL_UINT16(0, packet.length);

    TEST_ASSERT_EQUAL_PTR(NULL, packet.data);
    TEST_ASSERT_EQUAL_UINT16(0x1234, packet.crc);
}

void GIVEN_NULL_packet_WHEN_packet_get_type_called_THEN_false_returned() {
    PacketType type;
    TEST_ASSERT_FALSE(packet_get_type(NULL, &type));
}

void GIVEN_packet_WHEN_packet_get_type_called_THEN_true_returned() {
    PacketType type;
    Packet packet = (Packet) {
        .type = 0,
        .length = 0,
        .data = NULL,
        .crc = 0x1234
    };
    TEST_ASSERT_TRUE(packet_get_type(&packet, &type));
}

void GIVEN_packet_WHEN_packet_get_type_called_THEN_valid_type_returned() {

    Packet packet = (Packet) {
        .type = 0,
        .length = 0,
        .data = NULL,
        .crc = 0x1234
    };

    PacketType types[] = {ACK, NACK, RESEND, CMD, DATA, UNDEFINED};
    for(uint16_t i = 0; i < 6; i++) {
        packet.type = types[i];

        PacketType type;

        TEST_ASSERT_TRUE(packet_get_type(&packet, &type));

        TEST_ASSERT_EQUAL(types[i], type);
    }
}

void GIVEN_packet_WHEN_packet_verify_crc_called_THEN_true_returned() {
    Packet packet = (Packet) {
        .type = 0,
        .length = 0,
        .data = NULL,
        .crc = 0x1234
    };

    TEST_ASSERT_TRUE(packet_verify_crc(&packet));
}

int main() {
    UNITY_BEGIN();

    RUN_TEST(GIVEN_NULL_bytes_WHEN_packet_create_called_THEN_false_returned);
    RUN_TEST(GIVEN_NULL_packet_create_called_THEN_false_returned);
    RUN_TEST(GIVEN_length_less_than_5_WHEN_packet_create_called_THEN_false_returned);

    RUN_TEST(GIVEN_length_different_than_actual_data_length_WHEN_packet_create_called_THEN_false_returned);
    RUN_TEST(GIVEN_valid_packet_bytes_WHEN_packet_create_called_THEN_correct_packet_is_created);
    RUN_TEST(GIVEN_packet_bytes_without_data_WHEN_packet_create_called_THEN_correct_packed_is_created);

    RUN_TEST(GIVEN_NULL_packet_WHEN_packet_get_type_called_THEN_false_returned);
    RUN_TEST(GIVEN_packet_WHEN_packet_get_type_called_THEN_true_returned);
    RUN_TEST(GIVEN_packet_WHEN_packet_get_type_called_THEN_valid_type_returned);

    RUN_TEST(GIVEN_packet_WHEN_packet_verify_crc_called_THEN_true_returned);

    return UNITY_END();
}
