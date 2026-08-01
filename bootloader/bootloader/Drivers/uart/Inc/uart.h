#ifndef UART_H
#define UART_H


#include "circular_buffer.h"
#include "stm32f4xx_hal.h"
#include "uart_types.h"

#define UART_WRITE_LITERAL(uart_ptr, str) uart_write(uart_ptr, (uint8_t *)(str), sizeof(str) - 1)

bool uart_init(Uart *uart, UART_HandleTypeDef *uart_handle,
               uint8_t *tx_buffer, uint16_t tx_n,
               uint8_t *rx_buffer, uint16_t rx_n);
void uart_flush(Uart *uart);
bool uart_write_byte(Uart *uart, const uint8_t data);
uint16_t uart_write(Uart *uart, const uint8_t *data, const uint16_t length);

bool uart_rx_start(Uart *uart);
bool uart_rx_end(Uart *uart);
uint16_t uart_read(Uart *uart, uint8_t *data, const uint16_t length);

#endif // UART_H
