#include "esp32_commands.h"
#include "uart.h"

Esp32CommandStatus esp32_command_send_blocking(const Esp32 *esp32, const uint8_t *command, const uint8_t n) {
    if(esp32 == NULL || command == NULL) return ESP32_COMMAND_ERROR;
    if(command[n - 2] != '\r' || command[n - 1] != '\n') return ESP32_COMMAND_MISSING_LINE_END;


    uint16_t written = uart_write(esp32->uart, command, n);

    if(written == n) {
        return ESP32_COMMAND_SEND;
    } else if(written < n) {

        uint8_t write_idx = written;
        uint8_t write_size = n - written;

        while(1) {
            written = uart_write(esp32->uart, &command[write_idx], write_size);

            if(written == 0) {
                return ESP32_COMMAND_SEND;
            } else {
                write_idx += written; 
                write_size -= written;
            }
        }
    }
}


//todo: implement
bool esp32_command_receive(Esp32 *esp32) {
    return false;
}
