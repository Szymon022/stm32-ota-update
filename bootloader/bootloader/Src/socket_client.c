#include "socket_client.h"
#include "esp32.h"
#include "packet.h"
#include <stdio.h>

#define AT_TCP_CONNECT(ip, port) "AT+CIPSTART=\"TCP\",\"%s\",%s\r\n", (ip), (port)
#define AT_TCP_CLOSE "AT+CIPCLOSE=0\r\n"
#define AT_TCP_CLOSE_LENGTH sizeof(AT_TCP_CLOSE)

bool socket_init(SocketClient *client, Esp32 *esp32)
{
    if(!client) return false;

    client->esp32 = esp32;
    client->state = SOCKET_DISCONNECTED;

    return true;
}

void socket_tick(SocketClient *client) 
{
    if(!client) return;

    switch(client->state) {
        case SOCKET_DISCONNECTED:
            break;
        
        case SOCKET_CONNECTING:
        {
            Esp32Status status = esp32_receive_at_response(client->esp32, NULL, NULL);

            if(status == ESP32_STATUS_OK) {
                client->state = SOCKET_CONNECTED;
                break;
            } else if(status != ESP32_STATUS_PENDING) {
                client->state = SOCKET_DISCONNECTED;
                break;
            }

            break;
        }
        
        case SOCKET_CONNECTED:
            break;

        case SOCKET_SENDING:
        {
            Esp32Status status = esp32_send_binary(client->esp32, client->send_buffer, client->send_length);

            if(status == ESP32_STATUS_OK) {
                client->state = SOCKET_CONNECTED;
                break;
            } else if(status == ESP32_STATUS_PENDING) {
                break;
            } else {
                client->state = SOCKET_ERROR;
                break;
            }

            break;
        }

        case SOCKET_RESPONSE_READY:
            break;
        
        default:
            break;
    }
}

bool socket_connect(SocketClient *client, const char *ip, const char *port)
{
    if(!client || !ip || !port) return false;

    if(client->state != SOCKET_DISCONNECTED) return false;

    uint16_t length = snprintf(
        (char *)client->send_buffer,
        sizeof(client->send_buffer), 
        AT_TCP_CONNECT(ip, port)
    );

    Esp32Status status = esp32_send_at_command(client->esp32, client->send_buffer, length);

    if(status == ESP32_STATUS_OK) {
        client->state = SOCKET_CONNECTING;
        return true;
    } else if(status == ESP32_STATUS_PENDING) {
        return false;
    } else {
        client->state = SOCKET_ERROR;
        return false;
    }
}

bool socket_disconnect(SocketClient *client) 
{
    if(!client) return false;
    if(client->state != SOCKET_CONNECTED) return false;

    Esp32Status status = esp32_send_at_command(client->esp32, (uint8_t *)AT_TCP_CLOSE, AT_TCP_CLOSE_LENGTH);

    if(status == ESP32_STATUS_OK) {
        client->state = SOCKET_DISCONNECTING;
        return true;
    } else if(status == ESP32_STATUS_PENDING) {
        return false;
    } else {
        client->state = SOCKET_ERROR;
        return false;
    }
}

bool is_socket_connected(const SocketClient *client)
{
    if(!client) return false;

    return client->state == SOCKET_CONNECTED;
}

bool is_socket_disconnected(const SocketClient *client) 
{
    if(!client) return false;

    return client->state == SOCKET_DISCONNECTED;
}

bool socket_send(SocketClient *client, const Packet *packet)
{
    if(!client || !packet || client->state != SOCKET_CONNECTED) return false;

    bool converted = packet_to_bytes(packet, client->send_buffer, MAX_SEND_BUFFER_LENGTH, &client->send_length);
    if(!converted) return false;

    client->state = SOCKET_SENDING;
    return false;
}

bool socket_receive(SocketClient *client, Packet *packet)
{
    if(!client || !packet || client->state != SOCKET_CONNECTED) return false;

    uint8_t *response;
    uint16_t response_length = 0;
    Esp32Status status = esp32_receive_at_response(client->esp32, &response, &response_length);

    if(status == ESP32_STATUS_OK) {
        client->state = SOCKET_CONNECTED;

        if(!packet_create(response, response_length, packet)) {
            client->state = SOCKET_ERROR;
            return false;
        }

        esp32_clear_at_response(client->esp32);
        return true;
    } else if(status == ESP32_STATUS_PENDING) {
        return false;
    } else {
        client->state = SOCKET_ERROR;
        return false;
    }
}
