#include "esp32_commands.h"
#include "uart.h"

static bool is_ends_with_newline(const uint8_t *buffer, const uint16_t n) {
    if(buffer == NULL || n < 2) return false;
    return buffer[n - 2] == '\r' && buffer[n - 1] == '\n';
}

Esp32CommandStatus esp32_command_send_blocking(const Esp32 *esp32, const uint8_t *command, const uint8_t n) {
    if(esp32 == NULL || command == NULL) return ESP32_COMMAND_ERROR;
    if(!is_ends_with_newline(command, n)) return ESP32_COMMAND_MISSING_LINE_END;


    uint16_t written = uart_write(esp32->uart, command, n);

    if(written == n) {
        return ESP32_COMMAND_SEND;
    } else {

        uint8_t write_idx = written;
        uint8_t write_size = n - written;

        while(write_idx < n) {
            written = uart_write(esp32->uart, &command[write_idx], write_size);

            if(written == 0) {
                return ESP32_COMMAND_SEND;
            } else {
                write_idx += written; 
                write_size -= written;
            }
        }
        return ESP32_COMMAND_SEND;
    }
}


uint16_t esp32_receive_response_blocking(Esp32 *esp32, uint8_t *response, const uint16_t n) {
    if(esp32 == NULL || response == NULL) return 0;

    uart_flush(esp32->uart);

    uint16_t read_bytes = 0;
    uint16_t read_size = n;

    do {
        uint16_t read = uart_read(esp32->uart, &response[read_bytes], read_size);
        read_bytes += read;
        read_size -= read;
    } while(read_bytes < n - 1 && !is_ends_with_newline(response, read_bytes));

    if(is_ends_with_newline(response, read_bytes)) {
        response[read_bytes] = '\0';
        return read_bytes;
    } else {
        return 0;
    }
}
