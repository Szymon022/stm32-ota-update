#include "uart.h"


#define MAX_REGISTERED_UARTS 2
static uint8_t registered_uarts = 0;
static Uart *uart_registry[MAX_REGISTERED_UARTS] = {NULL};

static void register_uart(Uart *uart) {
    for(uint8_t i = 0; i < MAX_REGISTERED_UARTS; i++) {
        if(uart_registry[i] == NULL) {
            uart_registry[i] = uart;
            registered_uarts++;
            return;
        }
    }
}

static Uart *get_uart_instance(const UART_HandleTypeDef* uart_handle) {
    if(registered_uarts == 0) {
        return NULL;
    }

    for(uint8_t i = 0; i < MAX_REGISTERED_UARTS; i++) {
        Uart *tmp = uart_registry[i];
        if(tmp != NULL && tmp->uart_handle == uart_handle) {
            return tmp;
        }
    }

    return NULL;
}

static bool uart_start_transfer(Uart *uart) {

    // everything was transferred or nothing to send
    if(!circ_buffer_read(&uart->tx_buffer, &uart->tx_byte)) {
        uart->is_transferring = false;
        return false;
    }

    if(HAL_UART_Transmit_IT(uart->uart_handle, &uart->tx_byte, 1) != HAL_OK) {
        uart->is_transferring = false;
        return false;
    }

    uart->is_transferring = true;
    return true;
}

void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart) {
    Uart *uart = get_uart_instance(huart);
    if(uart == NULL) return;

    uart->is_transferring = false;
    uart_start_transfer(uart);
}

bool uart_init(Uart *uart, UART_HandleTypeDef *uart_handle, uint8_t *tx_buffer, uint16_t tx_n) {
    if(registered_uarts == MAX_REGISTERED_UARTS) return false;
    if(uart == NULL || uart_handle == NULL || tx_buffer == NULL) return false; 

    CircBuffer circ_tx_buffer;
    if(!circ_buffer_init(&circ_tx_buffer, tx_buffer, tx_n)) {
        return false;
    }

    uart->tx_buffer = circ_tx_buffer;
    uart->uart_handle = uart_handle;
    uart->is_transferring = false;

    register_uart(uart);

    return true;
}

bool uart_write_byte(Uart *uart, const uint8_t data) {
    __disable_irq();

    if (!circ_buffer_write(&uart->tx_buffer, data)) {
        __enable_irq();
        return false;
    }

    if (!uart->is_transferring) {
        bool transfer_started = uart_start_transfer(uart);
        __enable_irq();
        return transfer_started;
    }
    __enable_irq();

    return true;
}

bool uart_write(Uart *uart, const uint8_t *data, const uint16_t length) {
    for(uint16_t i = 0; i < length; i++) {
        if(!uart_write_byte(uart, data[i])) return false;
    }
    return true;
}
