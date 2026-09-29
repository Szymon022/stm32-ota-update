#ifndef SOCKET_CLIENT_H
#define SOCKET_CLIENT_H

#include "esp32.h"
#include "packet_defs.h"
#include <stdbool.h>
#include <stdint.h>

#define MAX_BUFFER_LENGTH 512U
#define MAX_RESEND_COUNT 5

typedef enum {
    SOCKET_IDLE,
    SOCKET_SENDING,
    SOCKET_SENDING_STATUS,
    SOCKET_RECEIVING_STATUS,
    SOCKET_PROCESSING_STATUS,
    SOCKET_START_RECEIVING,
    SOCKET_STARTING_RESEND,
    SOCKET_RECEIVING,
    SOCKET_PROCESSING_RECEIVED_PACKET,
    SOCKET_ERROR
} SocketState;

typedef enum {
    SOCKET_DISCONNECTED,
    SOCKET_CONNECTED,
    SOCKET_DISCONNECTING_SEND,
    SOCKET_DISCONNECTING_RECEIVE,
    SOCKET_CONNECTING_SEND,
    SOCKET_CONNECTING_RECEIVE,
} SocketConnectionState;

typedef enum {
    SOCKET_TASK_STARTED,
    SOCKET_TASK_BUSY,
    SOCKET_TASK_REJECTED
} SocketTaskStatus;

typedef enum {
    SOCKET_STATUS_UNAVAILABLE,
    SOCKET_STATUS_OK
} SocketStatus;

typedef struct {
    Esp32 *esp32;

    uint8_t sequence_number;
    int16_t last_send_sequence_number;
    int16_t last_received_sequence_number;

    uint8_t send_buffer[MAX_BUFFER_LENGTH];
    uint16_t send_length;

    uint8_t status_buffer[32];
    uint16_t status_length;
    SocketState on_status_send;

    Packet received_packet;
    uint8_t response_buffer[MAX_BUFFER_LENGTH];
    uint16_t response_length;
    SocketStatus response_status;
    bool response_cached;
    uint8_t resend_counter;

    SocketState state;
    SocketConnectionState connection_state;
} SocketClient;

bool socket_init(SocketClient *client, Esp32 *esp32);
void socket_tick(SocketClient *client);

SocketTaskStatus socket_connect(SocketClient *client, const char *ip, const char *port);
SocketTaskStatus socket_disconnect(SocketClient *client);

bool socket_is_connected(const SocketClient *client);

SocketTaskStatus socket_send(SocketClient *client, uint8_t *data, uint16_t length);
SocketTaskStatus socket_receive(SocketClient *client);

bool socket_get_response(SocketClient *client, uint8_t **data, uint16_t *length, SocketStatus *status);

#endif // SOCKET_CLIENT_H
