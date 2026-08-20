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

    uart_start_transfer(uart);
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart) {
    Uart *uart = get_uart_instance(huart);
    if(uart == NULL || !uart->is_rx_enabled) return;

    circ_buffer_write(&uart->rx_buffer, uart->rx_byte);
    HAL_UART_Receive_IT(uart->uart_handle, &uart->rx_byte, 1);
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart) {
    Uart *uart = get_uart_instance(huart);
    if(uart == NULL || !uart->is_rx_enabled) return;

    // if ORE error resume receiving bytes
    if(huart->ErrorCode & HAL_UART_ERROR_ORE) {
        HAL_UART_Receive_IT(uart->uart_handle, &uart->rx_byte, 1);
    }
}

bool uart_init(Uart *uart, UART_HandleTypeDef *uart_handle, uint8_t *tx_buffer, uint16_t tx_n, uint8_t *rx_buffer, uint16_t rx_n) {
    if(registered_uarts == MAX_REGISTERED_UARTS) return false;
    if(uart == NULL || uart_handle == NULL || tx_buffer == NULL) return false; 

    CircBuffer circ_tx_buffer;
    if(!circ_buffer_init(&circ_tx_buffer, tx_buffer, tx_n)) {
        return false;
    }

    if(rx_buffer != NULL) {
        CircBuffer circ_rx_buffer;
        if(!circ_buffer_init(&circ_rx_buffer, rx_buffer, rx_n)) {
            return false;
        }
        uart->rx_buffer = circ_rx_buffer;
    }

    uart->tx_buffer = circ_tx_buffer;
    uart->uart_handle = (void *)uart_handle;
    uart->is_transferring = false;
    uart->is_rx_enabled = false;

    register_uart(uart);

    return true;
}

void uart_flush(Uart *uart) {
    if(uart == NULL) return;

    __disable_irq();
    circ_buffer_flush(&uart->rx_buffer);
    __enable_irq();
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

uint16_t uart_write(Uart *uart, const uint8_t *data, const uint16_t length) {
    uint16_t count = 0;
    for(count = 0; count < length; count++) {
        if(!uart_write_byte(uart, data[count])) break;
    }
    return count;
}

uint16_t uart_read(Uart *uart, uint8_t *data, const uint16_t length) {
    if(uart == NULL || !uart->is_rx_enabled || data == NULL) {
        return 0;
    }
    __disable_irq();

    uint16_t bytes_read = 0;
    for(uint16_t i = 0; i < length; i++, bytes_read++) {
        if(!circ_buffer_read(&uart->rx_buffer, &data[i])) break;
    }
    __enable_irq();
    return bytes_read;
}

bool uart_rx_start(Uart *uart) {
    if(uart->is_rx_enabled) return true;

    uart->is_rx_enabled = HAL_UART_Receive_IT(uart->uart_handle, &uart->rx_byte, 1) == HAL_OK;
    return uart->is_rx_enabled;
}

bool uart_rx_end(Uart *uart) {
    if(!uart->is_rx_enabled) return true;

    if(HAL_UART_AbortReceive_IT(uart->uart_handle) == HAL_OK) {
        uart->is_rx_enabled = false;
    }
    return !uart->is_rx_enabled;
}
