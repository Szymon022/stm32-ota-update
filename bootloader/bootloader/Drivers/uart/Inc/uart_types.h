#ifndef UART_TYPES_H
#define UART_TYPES_H

#include "circular_buffer.h"

typedef struct {
    void *uart_handle;
    CircBuffer tx_buffer;
    CircBuffer rx_buffer;
    uint8_t tx_byte;
    uint8_t rx_byte;
    volatile bool is_transferring;
    volatile bool is_rx_enabled; 
} Uart;

#endif //UART_TYPES_H
