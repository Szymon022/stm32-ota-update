#ifndef SOCKET_CLIENT_H
#define SOCKET_CLIENT_H

#include "esp32.h"
#include "packet_defs.h"
#include <stdbool.h>
#include <stdint.h>

#define MAX_BUFFER_LENGTH 512U

typedef enum {
    SOCKET_DISCONNECTED,
    SOCKET_DISCONNECTING,
    SOCKET_CONNECTING,
    SOCKET_CONNECTED,
    SOCKET_SENDING,
    SOCKET_RESENDING_LAST,
    SOCKET_RECEIVING_STATUS,
    SOCKET_RECEIVING,
    SOCKET_RESPONSE_READY,
    SOCKET_ERROR
} SocketState;

typedef struct {
    Esp32 *esp32;
    uint16_t send_length;
    uint8_t send_buffer[MAX_BUFFER_LENGTH];
    uint16_t receive_length;
    uint8_t *receive_buffer;
    SocketState state;
} SocketClient;

bool socket_init(SocketClient *client, Esp32 *esp32);
void socket_tick(SocketClient *client);

bool socket_connect(SocketClient *client, const char *ip, const char *port);
bool socket_disconnect(SocketClient *client);

bool is_socket_connected(const SocketClient *client);
bool is_socket_disconnected(const SocketClient *client);

bool socket_send(SocketClient *client, const Packet *packet);
bool socket_receive(SocketClient *client, Packet *packet);


#endif // SOCKET_CLIENT_H
