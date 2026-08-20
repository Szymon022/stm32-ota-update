#include "unity.h"
#include "circular_buffer.h"

#define BUFFER_SIZE 4U
uint8_t buffer[BUFFER_SIZE];

CircBuffer sut;

extern void (*suite_setUp)(void);
extern void (*suite_tearDown)(void);

void circular_buffer_set_up(void) {
    circ_buffer_init(&sut, buffer, BUFFER_SIZE);
}

void circular_buffer_tear_down(void) {
}

void init() {
    bool is_success = circ_buffer_init(&sut, buffer, BUFFER_SIZE);
    TEST_ASSERT_TRUE(is_success);
}

void init_null_buffer() {
    bool is_success = circ_buffer_init(&sut, NULL, BUFFER_SIZE);
    TEST_ASSERT_FALSE(is_success);
}

void init_null_circ_buffer() {
    bool is_success = circ_buffer_init(NULL, buffer, BUFFER_SIZE);
    TEST_ASSERT_FALSE(is_success);
}

void write_return_true_if_buffer_not_full() {
    TEST_ASSERT_TRUE(circ_buffer_write(&sut, 'a'));
    TEST_ASSERT_TRUE(circ_buffer_write(&sut, 'a'));
    TEST_ASSERT_TRUE(circ_buffer_write(&sut, 'a'));
    // buffer full at BUFFER_SIZE - 1 because of circ_buffer impl
    TEST_ASSERT_FALSE(circ_buffer_write(&sut, 'a'));
    TEST_ASSERT_FALSE(circ_buffer_write(&sut, 'a'));
}

void write_return_false_when_buffer_null() {
    TEST_ASSERT_FALSE(circ_buffer_write(NULL, 'a'));
}

void can_write_returns_true_if_buffer_not_full() {
    for(uint8_t i = 0; i < BUFFER_SIZE - 1; i++) {
        TEST_ASSERT_TRUE(circ_buffer_can_write(&sut));
        circ_buffer_write(&sut, 'a');
    }
    TEST_ASSERT_FALSE(circ_buffer_can_write(&sut));
}

void can_write_returns_true_if_buffer_null() {
    TEST_ASSERT_FALSE(circ_buffer_can_write(NULL));
}

void can_read_returns_false_if_buffer_null() {
    TEST_ASSERT_FALSE(circ_buffer_can_read(NULL));
}

void can_read_returns_false_if_buffer_empty() {
    TEST_ASSERT_FALSE(circ_buffer_can_read(&sut));
}

void read_returns_false_if_buffer_empty() {
    uint8_t data;
    TEST_ASSERT_FALSE(circ_buffer_read(&sut, &data));
}

void read_returns_false_if_buffer_null(void) {
    uint8_t data;
    TEST_ASSERT_FALSE(circ_buffer_read(NULL, &data));
}

void read_returns_false_output_null_ptr(void) {
    TEST_ASSERT_FALSE(circ_buffer_read(&sut, NULL));
}

void read_correctly_reads_buffer_content(void) {
    uint8_t msg[] = "420";

    for(uint8_t i = 0; i < sizeof(msg) - 1; i++) {
        circ_buffer_write(&sut, msg[i]);
    }

    bool is_read;
    uint8_t read_byte;
    uint8_t expected_byte;

    for(uint8_t i = 0; i < sizeof(msg) - 1; i++) {
        expected_byte = msg[i];
        is_read = circ_buffer_read(&sut, &read_byte);
        TEST_ASSERT_TRUE(is_read);
        TEST_ASSERT_EQUAL_UINT8(expected_byte, read_byte);
    }

    // already read all bytes
    TEST_ASSERT_FALSE(circ_buffer_read(&sut, &read_byte));

}

void wraps_around_after_last_index(void) {
    uint8_t data;

    circ_buffer_write(&sut, '0');
    circ_buffer_write(&sut, '1');
    circ_buffer_write(&sut, '2');
    TEST_ASSERT(sut.write_idx == 3);
    TEST_ASSERT(sut.read_idx == 0);

    circ_buffer_read(&sut, &data);
    circ_buffer_read(&sut, &data);
    circ_buffer_read(&sut, &data);
    TEST_ASSERT(sut.read_idx == 3);

    circ_buffer_write(&sut, '3');
    TEST_ASSERT(sut.write_idx == 0);

    circ_buffer_read(&sut, &data);
    TEST_ASSERT(sut.read_idx == 0);
}

void run_circular_buffer_test() {
    suite_setUp = circular_buffer_set_up;
    suite_tearDown = circular_buffer_tear_down;

    RUN_TEST(init);
    RUN_TEST(init_null_buffer);
    RUN_TEST(init_null_circ_buffer);

    RUN_TEST(write_return_true_if_buffer_not_full);
    RUN_TEST(write_return_false_when_buffer_null);

    RUN_TEST(can_write_returns_true_if_buffer_not_full);
    RUN_TEST(can_write_returns_true_if_buffer_null);

    RUN_TEST(read_returns_false_if_buffer_empty);
    RUN_TEST(read_returns_false_if_buffer_null);
    RUN_TEST(read_returns_false_output_null_ptr);
    RUN_TEST(read_correctly_reads_buffer_content);

    RUN_TEST(wraps_around_after_last_index);

    suite_setUp = NULL;
    suite_tearDown = NULL;
}
