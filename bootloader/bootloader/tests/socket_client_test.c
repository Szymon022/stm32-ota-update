#include "socket_client.h"
#include "unity.h"
#include "fff.h"
#include "unity_internals.h"

DEFINE_FFF_GLOBALS;

// esp mocks
FAKE_VALUE_FUNC(bool, esp32_init, Esp32 *, SerialModem *);
FAKE_VOID_FUNC(esp32_tick, Esp32 *);
FAKE_VALUE_FUNC(Esp32TaskStatus, esp32_send_at_command, Esp32 *, uint8_t *, uint16_t);
FAKE_VALUE_FUNC(Esp32TaskStatus, esp32_send_binary, Esp32 *, uint8_t *, uint16_t);
FAKE_VALUE_FUNC(bool, esp32_is_send_complete, const Esp32 *, Esp32SendStatus *);
FAKE_VALUE_FUNC(bool, esp32_is_response_ready, const Esp32 *, Esp32ResponseStatus *);
FAKE_VALUE_FUNC(Esp32TaskStatus, esp32_receive_at_response, Esp32 *);
FAKE_VALUE_FUNC(Esp32TaskStatus, esp32_receive_bin_response, Esp32 *);
FAKE_VALUE_FUNC(bool, esp32_get_response, Esp32 *, uint8_t **, uint16_t *);

// packet mocks
FAKE_VALUE_FUNC(bool, packet_create_data, Packet *, uint8_t *, uint16_t , uint8_t);
FAKE_VALUE_FUNC(bool, packet_create_status, Packet *, PacketType, uint8_t);
FAKE_VALUE_FUNC(bool, packet_from_bytes, uint8_t *, const uint16_t, Packet *);
FAKE_VALUE_FUNC(bool, packet_to_bytes, const Packet *, uint8_t *, uint16_t, uint16_t *);
FAKE_VALUE_FUNC(bool, packet_get_type, const Packet *, PacketType *); 
FAKE_VALUE_FUNC(bool, packet_verify_crc, const Packet *);
FAKE_VALUE_FUNC(uint16_t, packet_get_size, const Packet *);

void setUp() {
    RESET_FAKE(esp32_init);
    RESET_FAKE(esp32_tick);
    RESET_FAKE(esp32_send_at_command);
    RESET_FAKE(esp32_send_binary);
    RESET_FAKE(esp32_is_send_complete);
    RESET_FAKE(esp32_is_response_ready);
    RESET_FAKE(esp32_receive_at_response);
    RESET_FAKE(esp32_receive_bin_response);
    RESET_FAKE(esp32_get_response);
}

void tearDown() {
}

int main() {
    UNITY_BEGIN();

    return UNITY_END();
}

