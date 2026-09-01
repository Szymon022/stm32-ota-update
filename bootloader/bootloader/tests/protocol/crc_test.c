#include "crc.h"
#include "unity.h"

void setUp() {
}

void tearDown() {
}

void WHEN_crc_create_called_THEN_crc_returned() {
    TEST_ASSERT_EQUAL_UINT16(0xcafe, crc_create((uint8_t *)"data", 4));
}

void WHEN_crc_verify_called_THEN_true_returned() {
    TEST_ASSERT_TRUE(crc_verify((uint8_t *)"data", 4, 0xcafe));
}

int main() {
    UNITY_BEGIN();

    RUN_TEST(WHEN_crc_create_called_THEN_crc_returned);
    RUN_TEST(WHEN_crc_verify_called_THEN_true_returned);

    return UNITY_END();
}
