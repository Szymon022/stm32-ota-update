#include "unity.h"
#include "esp32_parsers.h"

void setUp() {
}

void tearDown() {
}


void parse_ipd_message_returns_false_if_data_null() {
    TEST_ASSERT_FALSE(parse_ipd_message(NULL, 10, NULL, NULL));
}

int main() {
    UNITY_BEGIN();

    RUN_TEST(parse_ipd_message_returns_false_if_data_null);

    return UNITY_END();
}
