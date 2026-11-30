#ifndef SOCKET_CLIENT_H
#define SOCKET_CLIENT_H

#include "esp32.h"
#include "framer.h"
#include "packet_defs.h"
#include <stdbool.h>
#include <stdint.h>

#define MAX_BUFFER_LENGTH 512U
#define MAX_RESEND_COUNT 5

typedef enum {
    SOCKET_IDLE,
    SOCKET_SENDING,
    SOCKET_RECEIVING_STATUS,
    SOCKET_PROCESSING_STATUS,
    SOCKET_STARTING_RESEND,
    SOCKET_PROCESSING_RECEIVED_PACKET,
} SocketState;

typedef enum {
    SOCKET_DISCONNECTED,
    SOCKET_CONNECTED,
    SOCKET_DISCONNECTING,
    SOCKET_CONNECTING,
} SocketConnectionState;

typedef enum {
    SOCKET_TASK_STARTED,
    SOCKET_TASK_BUSY,
    SOCKET_TASK_REJECTED
} SocketTaskStatus;

typedef enum {
    SOCKET_STATUS_OK,
    SOCKET_STATUS_ERROR,
    SOCKET_STATUS_TIMEOUT,
    SOCKET_STATUS_OVERFLOW
} SocketStatus;

typedef void (*SocketConnectionCallback)(bool is_connected, void *context);
typedef void (*SocketClientSendCallback)(SocketStatus status, void *context);
typedef void (*SocketClientDataReceived)(SocketStatus status, uint8_t *data, uint16_t length, void *context);

typedef struct {
    Esp32 *esp32;
    Framer framer;

    uint8_t sequence_number;
    int16_t last_send_sequence_number;
    int16_t last_received_sequence_number;
    uint32_t last_send_timestamp_ms;

    uint8_t send_buffer[MAX_BUFFER_LENGTH];
    uint16_t send_length;

    SocketConnectionCallback connection_callback;
    SocketClientDataReceived data_callback;
    SocketClientSendCallback send_callback;
    void *context;

    uint8_t status_buffer[32];
    uint16_t status_length;
    SocketState on_status_send;

    Packet received_packet;
    uint8_t resend_counter;

    SocketState state;
    SocketConnectionState connection_state;
} SocketClient;

bool socket_init(SocketClient *client, Esp32 *esp32, SocketConnectionCallback connection_callback, SocketClientDataReceived data_callback, void *context);
void socket_tick(SocketClient *client);

SocketTaskStatus socket_connect(SocketClient *client, const char *ip, const char *port, bool with_ssl);
SocketTaskStatus socket_disconnect(SocketClient *client);

bool socket_is_connected(const SocketClient *client);

SocketTaskStatus socket_send(SocketClient *client, uint8_t *data, uint16_t length, SocketClientSendCallback callback);

#endif // SOCKET_CLIENT_H
