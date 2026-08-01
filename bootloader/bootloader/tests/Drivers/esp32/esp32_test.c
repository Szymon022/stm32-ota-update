#include "esp32.h"
#include "unity.h"
#include "fff.h"

DEFINE_FFF_GLOBALS;

FAKE_VOID_FUNC(serial_modem_tick, SerialModem *);
FAKE_VALUE_FUNC(SerialModemTaskStatus, serial_modem_send, SerialModem *, const uint8_t *, const uint16_t);
FAKE_VALUE_FUNC(SerialModemTaskStatus, serial_modem_receive, SerialModem *, uint8_t *, const uint16_t, ResponseStatusParser);
FAKE_VALUE_FUNC(bool, serial_modem_is_send_complete, const SerialModem *, SerialModemSendStatus *);
FAKE_VALUE_FUNC(bool, serial_modem_is_response_available, const SerialModem *, uint16_t *, SerialModemResponseStatus *);

Esp32 sut;

void setUp() {}
void tearDown() {}

void esp32_init_fails_on_null_esp() {
    TEST_ASSERT_FALSE(esp32_init(NULL, NULL));
}

int main() {
    UNITY_BEGIN();

    RUN_TEST(esp32_init_fails_on_null_esp);

    return UNITY_END();
}
