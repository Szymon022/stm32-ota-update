#include "packet_defs.h"
#include "unity.h"
#include "packet.h"
#include "fff.h"
#include "crc.h"

DEFINE_FFF_GLOBALS

FAKE_VALUE_FUNC(bool, crc_verify, const uint8_t *, const uint16_t, const uint16_t);
FAKE_VALUE_FUNC(uint16_t, crc_create, const uint8_t *, const uint16_t);

void setUp() {
    RESET_FAKE(crc_verify);
    RESET_FAKE(crc_create);
}

void tearDown() {

}

void GIVEN_NULL_packet_WHEN_packet_create_status_called_THEN_false_returned() {
    TEST_ASSERT_FALSE(packet_create_status(NULL, RESEND, 0));
}

void WHEN_packet_create_status_called_THEN_packet_with_empty_data_field_created() {
    crc_create_fake.return_val = 0xcafe;

    Packet packet;
    bool is_success = packet_create_status(&packet, RESEND, 0);

    TEST_ASSERT_TRUE(is_success);

    TEST_ASSERT_EQUAL(RESEND, packet.type);
    TEST_ASSERT_EQUAL_UINT16(0, packet.length);
    TEST_ASSERT_EQUAL_PTR(NULL, packet.data);
    TEST_ASSERT_EQUAL(0xcafe, packet.crc);
}

void WHEN_packet_create_status_called_THEN_crc_calculated_for_all_fields_except_crc_field_itsels() {
    crc_create_fake.return_val = 0xcafe;

    Packet packet;
    bool is_success = packet_create_status(&packet, RESEND, 0);

    TEST_ASSERT_TRUE(is_success);
    const uint8_t *crc_bytes = crc_create_fake.arg0_val;
    uint16_t crc_length = crc_create_fake.arg1_val;

    uint8_t bytes[256];
    uint16_t length;
    packet_to_bytes(&packet, bytes, 256, &length);

    TEST_ASSERT_EQUAL_UINT16(length - 2, crc_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(bytes, crc_bytes, length - 2);
}

void GIVEN_invalid_inputs_WHEN_packet_create_data_called_THEN_false_returned() {
    TEST_ASSERT_FALSE(packet_create_data(NULL, (uint8_t *)"data", 4, 0));

    Packet packet;
    TEST_ASSERT_FALSE(packet_create_data(&packet, NULL, 4, 0));

    TEST_ASSERT_FALSE(packet_create_data(&packet, (uint8_t *)"data", 0, 0));
}

void WHEN_packet_create_data_called_THEN_packet_with_data_field_filled_created() {
    crc_create_fake.return_val = 0xcafe;

    Packet packet;
    bool is_success = packet_create_data(&packet, (uint8_t *)"data", 4, 0);

    TEST_ASSERT_TRUE(is_success);

    TEST_ASSERT_EQUAL(DATA, packet.type);
    TEST_ASSERT_EQUAL_UINT16(4, packet.length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY((uint8_t *)"data", packet.data, 4);
    TEST_ASSERT_EQUAL_UINT16(0xcafe, packet.crc);
}

void WHEN_packet_create_data_called_THEN_crc_calculated_from_all_fields_except_crc_field_itself() {
    crc_create_fake.return_val = 0xcafe;

    Packet packet;
    bool is_success = packet_create_data(&packet, (uint8_t *)"data", 4, 0);

    TEST_ASSERT_TRUE(is_success);

    const uint8_t *crc_bytes = crc_create_fake.arg0_val;
    uint16_t crc_length = crc_create_fake.arg1_val;

    uint8_t bytes[256];
    uint16_t length;
    packet_to_bytes(&packet, bytes, 256, &length);

    // compare actual bytes used to calculate crc
    TEST_ASSERT_EQUAL_UINT8_ARRAY(bytes, crc_bytes, length - 2);
    TEST_ASSERT_EQUAL_UINT16(length - 2, crc_length);
}

void GIVEN_NULL_bytes_WHEN_packet_from_bytes_called_THEN_false_returned() {
    Packet packet;

    TEST_ASSERT_FALSE(packet_from_bytes(NULL, 0, &packet));
}

void GIVEN_NULL_packet_from_bytes_called_THEN_false_returned() {
    uint8_t *bytes = "abcdefg";

    TEST_ASSERT_FALSE(packet_from_bytes(bytes, 7, NULL));
}

void GIVEN_length_less_than_5_WHEN_packet_from_bytes_called_THEN_false_returned() {
    uint8_t *bytes = "cafe";
    TEST_ASSERT_FALSE(packet_from_bytes(bytes, 4, NULL));
}

void GIVEN_length_different_than_actual_data_length_WHEN_packet_from_bytes_called_THEN_false_returned() {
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

    TEST_ASSERT_FALSE(packet_from_bytes(bytes, sizeof(bytes), &packet));
}

void GIVEN_valid_packet_bytes_WHEN_packet_from_bytes_called_THEN_correct_packet_is_created() {
    uint16_t data_length = 4;
    uint8_t data[] = { 0xca, 0xfe, 0xba, 0xbe };
    uint8_t bytes[] = {
        // sync bytes
        PACKET_SYNC_BYTES & 0xff,
        (PACKET_SYNC_BYTES >> 8) & 0xff,
        // type
        DATA,
        // sequence number
        69,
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

    TEST_ASSERT_TRUE(packet_from_bytes(bytes, sizeof(bytes), &packet));

    TEST_ASSERT_EQUAL_UINT16(PACKET_SYNC_BYTES, packet.sync_bytes);
    TEST_ASSERT_EQUAL_UINT8(DATA, packet.type);
    TEST_ASSERT_EQUAL_UINT8(69, packet.sequence_number);
    TEST_ASSERT_EQUAL_UINT16(4, packet.length);

    TEST_ASSERT_EQUAL_UINT8_ARRAY(data, packet.data, 4);
    TEST_ASSERT_EQUAL_UINT16(0x1234, packet.crc);
}

void GIVEN_valid_packet_bytes_AND_bytes_padded_with_garbage_WHEN_packet_from_bytes_called_THEN_correct_packet_is_created() {
    uint16_t data_length = 4;
    uint8_t data[] = { 0xca, 0xfe, 0xba, 0xbe };
    uint8_t bytes[] = {
        // garbage bytes
        0xca,
        0xfe,
        0x1f,
        0x69,
        // sync bytes
        PACKET_SYNC_BYTES & 0xff,
        (PACKET_SYNC_BYTES >> 8) & 0xff,
        // type
        DATA,
        // sequence number
        69,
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
        // garbage bytes
        0xca,
        0xfe,
        0x1f,
        0x69,
    };

    Packet packet;

    TEST_ASSERT_TRUE(packet_from_bytes(bytes, sizeof(bytes), &packet));

    TEST_ASSERT_EQUAL_UINT16(PACKET_SYNC_BYTES, packet.sync_bytes);
    TEST_ASSERT_EQUAL_UINT8(DATA, packet.type);
    TEST_ASSERT_EQUAL_UINT8(69, packet.sequence_number);
    TEST_ASSERT_EQUAL_UINT16(4, packet.length);

    TEST_ASSERT_EQUAL_UINT8_ARRAY(data, packet.data, 4);
    TEST_ASSERT_EQUAL_UINT16(0x1234, packet.crc);
}

void GIVEN_packet_bytes_without_data_WHEN_packet_from_bytes_called_THEN_correct_packed_is_created() {
    uint16_t data_length = 0;
    uint8_t bytes[] = {
        // sync bytes
        PACKET_SYNC_BYTES & 0xff,
        (PACKET_SYNC_BYTES >> 8) & 0xff,
        // type
        ACK,
        // sequence number
        69,
        // data length (little endian)
        data_length & 0xff,
        (data_length >> 8) & 0xff,
        // no data
        // crc: 2 bytes
        0x34,
        0x12,
    };

    Packet packet;

    TEST_ASSERT_TRUE(packet_from_bytes(bytes, sizeof(bytes), &packet));

    TEST_ASSERT_EQUAL_UINT16(PACKET_SYNC_BYTES, packet.sync_bytes);
    TEST_ASSERT_EQUAL_UINT8(ACK, packet.type);
    TEST_ASSERT_EQUAL_UINT8(69, packet.sequence_number);
    TEST_ASSERT_EQUAL_UINT16(0, packet.length);

    TEST_ASSERT_EQUAL_PTR(NULL, packet.data);
    TEST_ASSERT_EQUAL_UINT16(0x1234, packet.crc);
}

void GIVEN_packet_bytes_without_data_AND_bytes_padded_with_garbage_WHEN_packet_from_bytes_called_THEN_correct_packed_is_created() {
    uint16_t data_length = 0;
    uint8_t bytes[] = {
        // garbage bytes
        0xca,
        0xfe,
        0x1f,
        0x69,
        // sync bytes
        PACKET_SYNC_BYTES & 0xff,
        (PACKET_SYNC_BYTES >> 8) & 0xff,
        // type
        ACK,
        // sequence number
        69,
        // data length (little endian)
        data_length & 0xff,
        (data_length >> 8) & 0xff,
        // no data
        // crc: 2 bytes
        0x34,
        0x12,
        // garbage bytes
        0xca,
        0xfe,
        0x1f,
        0x69,
    };

    Packet packet;

    TEST_ASSERT_TRUE(packet_from_bytes(bytes, sizeof(bytes), &packet));

    TEST_ASSERT_EQUAL_UINT16(PACKET_SYNC_BYTES, packet.sync_bytes);
    TEST_ASSERT_EQUAL_UINT8(ACK, packet.type);
    TEST_ASSERT_EQUAL_UINT8(69, packet.sequence_number);
    TEST_ASSERT_EQUAL_UINT16(0, packet.length);

    TEST_ASSERT_EQUAL_PTR(NULL, packet.data);
    TEST_ASSERT_EQUAL_UINT16(0x1234, packet.crc);
}

void GIVEN_NULL_packet_WHEN_packet_to_bytes_called_THEN_false_returned() {
    uint8_t bytes[64];
    uint16_t actual_length = 0;

    TEST_ASSERT_FALSE(packet_to_bytes(NULL, &bytes, 64, &actual_length));
}

void GIVEN_NULL_bytes_WHEN_packet_to_bytes_called_THEN_false_returned() {
    uint8_t data[] = {0xca, 0xfe, 0xba, 0xbe};
    Packet packet = (Packet) {
        .type = 0,
        .length = 4,
        .data = data,
        .crc = 0xbabe
    };

    uint16_t actual_length;

    TEST_ASSERT_FALSE(packet_to_bytes(&packet, NULL, 64, &actual_length));
}

void GIVEN_NULL_length_WHEN_packet_to_bytes_called_THEN_false_returned() {
    uint8_t data[] = {0xca, 0xfe, 0xba, 0xbe};
    Packet packet = (Packet) {
        .type = 0,
        .length = 4,
        .data = data,
        .crc = 0xbabe
    };

    uint8_t bytes[64];

    TEST_ASSERT_FALSE(packet_to_bytes(&packet, bytes, 64, NULL));
}

void GIVEN_max_length_less_than_packet_size_WHEN_packet_to_bytes_called_THEN_false_returned() {
    uint8_t data[] = {0xca, 0xfe, 0xba, 0xbe};
    // 1 + 2 + 4 + 2 = 9
    Packet packet = (Packet) {
        .type = 0,
        .length = 4,
        .data = data,
        .crc = 0xbabe
    };

    uint8_t bytes[8];
    uint16_t actual_length;

    TEST_ASSERT_FALSE(packet_to_bytes(&packet, bytes, 7, &actual_length));
}

void GIVEN_max_length_greater_or_equal_packet_size_WHEN_packet_to_bytes_called_THEN_true_returned() {
    uint8_t data[] = {0xca, 0xfe, 0xba, 0xbe};
    Packet packet = (Packet) {
        .sync_bytes = PACKET_SYNC_BYTES,
        .type = ACK,
        .sequence_number = 69,
        .length = 4,
        .data = data,
        .crc = 0xbabe
    };

    uint8_t expected_bytes[] = {
        // sequence number
        0x55,
        0xaa,
        // type
        0,
        // sequence number
        69,
        // length: 4 (10) == 0x0004 (16) (little endian)
        0x04,
        0x00,
        // data
        0xca,
        0xfe,
        0xba,
        0xbe,
        // crc
        0xbe,
        0xba
    };

    uint8_t bytes[64] = {0};
    uint16_t actual_length;

    TEST_ASSERT_TRUE(packet_to_bytes(&packet, bytes, 12, &actual_length));
    TEST_ASSERT_EQUAL_UINT16(12, actual_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_bytes, bytes, sizeof(expected_bytes));

    TEST_ASSERT_TRUE(packet_to_bytes(&packet, bytes, sizeof(bytes), &actual_length));
    TEST_ASSERT_EQUAL_UINT16(12, actual_length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_bytes, bytes, sizeof(expected_bytes));
}

void GIVEN_NULL_packet_WHEN_packet_get_size_called_THEN_0_returned() {
    TEST_ASSERT_EQUAL_UINT16(0, packet_get_size(NULL));
}

void GIVEN_packet_WHEN_packet_get_size_called_THEN_actual_byte_size_returned() {
    uint8_t data[] = {0xca, 0xfe, 0xba, 0xbe};
    Packet packet = (Packet) {
        .sync_bytes = PACKET_SYNC_BYTES,
        .type = 0,
        .sequence_number = 69,
        .length = 4,
        .data = data,
        .crc = 0xbabe
    };

    TEST_ASSERT_EQUAL_UINT16(12, packet_get_size(&packet));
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

    PacketType types[] = {ACK, RESEND, CMD, DATA, UNDEFINED};
    for(uint16_t i = 0; i < 5; i++) {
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

    crc_verify_fake.return_val = true;

    TEST_ASSERT_TRUE(packet_verify_crc(&packet));
}

int main() {
    UNITY_BEGIN();

    RUN_TEST(GIVEN_NULL_packet_WHEN_packet_create_status_called_THEN_false_returned);
    RUN_TEST(WHEN_packet_create_status_called_THEN_packet_with_empty_data_field_created);
    RUN_TEST(WHEN_packet_create_status_called_THEN_crc_calculated_for_all_fields_except_crc_field_itsels);

    RUN_TEST(GIVEN_invalid_inputs_WHEN_packet_create_data_called_THEN_false_returned);
    RUN_TEST(WHEN_packet_create_data_called_THEN_packet_with_data_field_filled_created);
    RUN_TEST(WHEN_packet_create_data_called_THEN_crc_calculated_from_all_fields_except_crc_field_itself);

    RUN_TEST(GIVEN_NULL_bytes_WHEN_packet_from_bytes_called_THEN_false_returned);
    RUN_TEST(GIVEN_NULL_packet_from_bytes_called_THEN_false_returned);
    RUN_TEST(GIVEN_length_less_than_5_WHEN_packet_from_bytes_called_THEN_false_returned);
    RUN_TEST(GIVEN_length_different_than_actual_data_length_WHEN_packet_from_bytes_called_THEN_false_returned);
    RUN_TEST(GIVEN_valid_packet_bytes_WHEN_packet_from_bytes_called_THEN_correct_packet_is_created);
    RUN_TEST(GIVEN_valid_packet_bytes_AND_bytes_padded_with_garbage_WHEN_packet_from_bytes_called_THEN_correct_packet_is_created);
    RUN_TEST(GIVEN_packet_bytes_without_data_WHEN_packet_from_bytes_called_THEN_correct_packed_is_created);
    RUN_TEST(GIVEN_packet_bytes_without_data_AND_bytes_padded_with_garbage_WHEN_packet_from_bytes_called_THEN_correct_packed_is_created);

    RUN_TEST(GIVEN_NULL_bytes_WHEN_packet_to_bytes_called_THEN_false_returned);
    RUN_TEST(GIVEN_NULL_length_WHEN_packet_to_bytes_called_THEN_false_returned);
    RUN_TEST(GIVEN_NULL_length_WHEN_packet_to_bytes_called_THEN_false_returned);
    RUN_TEST(GIVEN_max_length_less_than_packet_size_WHEN_packet_to_bytes_called_THEN_false_returned);
    RUN_TEST(GIVEN_max_length_greater_or_equal_packet_size_WHEN_packet_to_bytes_called_THEN_true_returned);

    RUN_TEST(GIVEN_NULL_packet_WHEN_packet_get_size_called_THEN_0_returned);
    RUN_TEST(GIVEN_packet_WHEN_packet_get_size_called_THEN_actual_byte_size_returned);

    RUN_TEST(GIVEN_NULL_packet_WHEN_packet_get_type_called_THEN_false_returned);
    RUN_TEST(GIVEN_packet_WHEN_packet_get_type_called_THEN_true_returned);
    RUN_TEST(GIVEN_packet_WHEN_packet_get_type_called_THEN_valid_type_returned);

    RUN_TEST(GIVEN_packet_WHEN_packet_verify_crc_called_THEN_true_returned);

    return UNITY_END();
}
