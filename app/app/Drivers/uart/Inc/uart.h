#ifndef UART_H
#define UART_H


#include "circular_buffer.h"
#include "stm32f4xx_hal.h"

typedef struct {
    UART_HandleTypeDef *uart_handle;
    CircBuffer tx_buffer;
    uint8_t tx_byte;
    bool is_transferring;
} Uart;

bool uart_init(Uart *uart, UART_HandleTypeDef *uart_handle, uint8_t *tx_buffer, uint16_t tx_n);
bool uart_write_byte(Uart *uart, const uint8_t data);
uint16_t uart_write(Uart *uart, const uint8_t *data, const uint16_t length);

#endif // UART_H
