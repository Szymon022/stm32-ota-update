#include "crc.h"
#include "unity.h"
#include "unity_internals.h"

void setUp() {
}

void tearDown() {
}

void WHEN_crc16_calc_called_THEN_correct_crc16_returned()
{
    TEST_ASSERT_EQUAL_UINT16(0x29B1, crc16_calc((uint8_t *)"123456789", 9));
}


void WHEN_crc16_update_called_THEN_correct_crc16_returned()
{
    const uint8_t data[] = "123456789";

    uint16_t crc = CRC16_INIT;
    crc = crc16_update(crc, data, 4); // "1234"
    crc = crc16_update(crc, data + 4, 5); // "56789"

    TEST_ASSERT_EQUAL_UINT16(0x29B1, crc);
}

void WHEN_crc32_cal_called_THEN_correct_crc32_returned()
{
    TEST_ASSERT_EQUAL_UINT32(0xCBF43926, crc32_calc((uint8_t *)"123456789", 9));
}

void WHEN_crc32_update_called_THEN_correct_crc16_returned()
{
    const uint8_t data[] = "123456789";

    uint32_t crc = 0;
    crc = crc32_update(crc, data, 4); // "1234"
    crc = crc32_update(crc, data + 4, 5); // "56789"

    TEST_ASSERT_EQUAL_UINT32(0xCBF43926, crc);
}

int main() {
    UNITY_BEGIN();

    RUN_TEST(WHEN_crc16_calc_called_THEN_correct_crc16_returned);
    RUN_TEST(WHEN_crc16_update_called_THEN_correct_crc16_returned);

    RUN_TEST(WHEN_crc32_cal_called_THEN_correct_crc32_returned);
    RUN_TEST(WHEN_crc32_update_called_THEN_correct_crc16_returned);

    return UNITY_END();
}
