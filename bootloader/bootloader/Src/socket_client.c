#include "socket_client.h"
#include "esp32.h"
#include "packet.h"
#include "packet_defs.h"
#include <stdio.h>
#include <string.h>

#define AT_TCP_CONNECT(ip, port) "AT+CIPSTART=\"TCP\",\"%s\",%s\r\n", (ip), (port)
#define AT_TCP_CLOSE "AT+CIPCLOSE=0\r\n"
#define AT_TCP_CLOSE_LENGTH sizeof(AT_TCP_CLOSE)

bool socket_init(SocketClient *client, Esp32 *esp32)
{
    if(!client) return false;

    client->esp32 = esp32;

    client->send_length = 0;
    memset(&client->received_packet, 0, sizeof(client->received_packet));

    client->resend_counter = 0;

    client->connection_state = SOCKET_DISCONNECTED;
    client->state = SOCKET_IDLE;

    return true;
}

static void send_status_packet(SocketClient *client, PacketType type, SocketState on_error, SocketState on_success) 
{
    Packet resend_packet;
    if(!packet_create_status(&resend_packet, RESEND)) {
        client->state = on_error;
        return;
    }

    if(!packet_to_bytes(&resend_packet, client->send_buffer, MAX_BUFFER_LENGTH, &client->send_length)) {
        client->state = on_error;
        return;
    }

    Esp32TaskStatus status = esp32_send_binary(client->esp32, client->send_buffer, client->send_length);
    if(status == ESP32_TASK_STARTED) {
        client->state = on_success;
    } else if(status == ESP32_TASK_REJECTED) {
        client->state = on_error;
    }
}

static void handle_connected_state(SocketClient *client)
{
    if(!client || client->connection_state != SOCKET_CONNECTED) return;

    switch(client->state) {
        case SOCKET_SENDING:
        {
            Esp32SendStatus send_status;
            if(!esp32_is_send_complete(client->esp32, &send_status)) {
                break;
            }

            if(send_status != ESP32_SEND_OK) {
                client->state = SOCKET_IDLE;
                break;
            }

            Esp32TaskStatus status = esp32_receive_bin_response(client->esp32);

            if(status == ESP32_TASK_STARTED) {
                client->state = SOCKET_RECEIVING_STATUS;
                break;
            } else if(status == ESP32_TASK_BUSY) {
                break;
            } else {
                client->state = SOCKET_IDLE;
                break;
            }

            break;
        }

        case SOCKET_RECEIVING_STATUS:
        {
            Esp32ResponseStatus response_status;
            if(!esp32_is_response_ready(client->esp32, &response_status)) {
                break;
            }

            if(response_status != ESP32_RESPONSE_OK) {
                client->state = SOCKET_IDLE;
                break;
            }

            uint8_t *response;
            uint16_t response_length;
            esp32_get_response(client->esp32, &response, &response_length);

            if(!packet_from_bytes(response, response_length, &client->received_packet)) {
                client->state = SOCKET_IDLE;
                break;
            }

            client->state = SOCKET_PROCESSING_STATUS;
            break;
        }

        case SOCKET_PROCESSING_STATUS:
        {
            Packet *packet = &client->received_packet;
            // yeah, this is going to get called multiple times
            bool is_crc_valid = packet_verify_crc(packet);

            if(!is_crc_valid || (is_crc_valid && packet->type == RESEND)) {
                if(client->resend_counter > MAX_RESEND_COUNT) {
                    client->state = SOCKET_IDLE;
                    break;
                }

                Esp32TaskStatus status = esp32_send_binary(client->esp32, client->send_buffer, client->send_length);
                if(status == ESP32_TASK_STARTED) {
                    client->state = SOCKET_SENDING;
                    client->resend_counter++;
                } else if(status == ESP32_TASK_REJECTED) {
                    client->state = SOCKET_IDLE; 
                }
                break;
            } else if(packet->type == ACK) {
                client->state = SOCKET_IDLE;
                break;
            } else {
                // At this stage the only valid server reponse is ACK or RESEND.
                // Actual response from the server is in different state.
                client->state = SOCKET_IDLE;
                break;
            }
            break;
        }

        case SOCKET_RECEIVING:
        {
            Esp32ResponseStatus response_status;
            if(!esp32_is_response_ready(client->esp32, &response_status)) {
                break;
            }

            if(response_status != ESP32_RESPONSE_OK) {
                client->state = SOCKET_IDLE;
                break;
            }

            uint8_t *response;
            uint16_t response_length;
            esp32_get_response(client->esp32, &response, &response_length);

            if(!packet_from_bytes(response, response_length, &client->received_packet)) {
                client->state = SOCKET_IDLE;
                break;
            }
            client->state = SOCKET_PROCESSING_RECEIVED_PACKET;

            break;
        }

        case SOCKET_PROCESSING_RECEIVED_PACKET:
        {
            Packet *packet = &client->received_packet;
            if(!packet_verify_crc(packet)) {
                send_status_packet(client, RESEND, SOCKET_IDLE, SOCKET_RECEIVING);
                break;
            } else if(packet->type == DATA) {
                send_status_packet(client, ACK, SOCKET_IDLE, SOCKET_IDLE);
                break;
            } else {
                // At this point only DATA and CMD are valid, but ONLY DATA is supported by now.
                client->state = SOCKET_IDLE;
                break;
            }
        }

        default:
        {
            client->state = SOCKET_IDLE;
            break;
        }
    }
}

static void handle_send_connection_change(SocketClient *client, SocketConnectionState on_success, SocketConnectionState on_error)
{
    if(!client || on_error == on_success) return;

    Esp32SendStatus send_status;
    if(!esp32_is_send_complete(client->esp32, &send_status)) {
        return;
    }

    if(send_status != ESP32_SEND_OK) {
        client->connection_state = on_error;
        return;
    }

    Esp32TaskStatus status = esp32_receive_at_response(client->esp32);
    if(status == ESP32_TASK_STARTED) {
        client->connection_state = on_success;
    } else if(status == ESP32_TASK_REJECTED) {
        client->connection_state = on_error;
    }
    return;
}

static void handle_receive_connection_change(SocketClient *client, SocketConnectionState on_success, SocketConnectionState on_error)
{
    if(!client || on_error == on_success) return;

    Esp32ResponseStatus response_status;
    if(!esp32_is_response_ready(client->esp32, &response_status)) {
        return;
    }

    if(response_status != ESP32_RESPONSE_OK) {
        client->connection_state = on_error;
        return;
    }

    client->connection_state = on_success;
    return;
}

void socket_tick(SocketClient *client) 
{
    if(!client) return;

    switch(client->connection_state) {
        case SOCKET_DISCONNECTED:
            break;

        case SOCKET_CONNECTED: 
        {
            handle_connected_state(client);
            break;
        }

        case SOCKET_CONNECTING_SEND:
        {
            handle_send_connection_change(client, SOCKET_CONNECTING_RECEIVE, SOCKET_DISCONNECTED);
            break;
        }


        case SOCKET_CONNECTING_RECEIVE:
        {
            handle_receive_connection_change(client, SOCKET_CONNECTED, SOCKET_DISCONNECTED);
            break;
        }

        case SOCKET_DISCONNECTING_SEND:
        {
            handle_send_connection_change(client, SOCKET_DISCONNECTING_RECEIVE, SOCKET_CONNECTED);
            break;
        }

        case SOCKET_DISCONNECTING_RECEIVE:
        {
            handle_receive_connection_change(client, SOCKET_DISCONNECTED, SOCKET_CONNECTED);
            break;
        }

        default:
        {
            break;
        }
    }
}

SocketTaskStatus socket_connect(SocketClient *client, const char *ip, const char *port)
{
    if(!client || !ip || !port) return SOCKET_TASK_REJECTED;
    if(client->state != SOCKET_IDLE || socket_is_connected(client)) return SOCKET_TASK_REJECTED;

    uint16_t length = snprintf((char *)client->send_buffer, sizeof(client->send_buffer), AT_TCP_CONNECT(ip, port));
    client->send_length = length;

    Esp32TaskStatus status = esp32_send_at_command(client->esp32, client->send_buffer, client->send_length);

    if(status == ESP32_TASK_STARTED) {
        client->connection_state = SOCKET_CONNECTING_SEND;
        return SOCKET_TASK_STARTED;
    } else if(status == ESP32_TASK_BUSY) {
        return SOCKET_TASK_BUSY;
    } else {
        return SOCKET_TASK_REJECTED;
    }
}

SocketTaskStatus socket_disconnect(SocketClient *client) 
{
    if(!client) return SOCKET_TASK_REJECTED;
    if(client->state != SOCKET_IDLE || !socket_is_connected(client)) return SOCKET_TASK_REJECTED;

    Esp32TaskStatus status = esp32_send_at_command(client->esp32, (uint8_t *)AT_TCP_CLOSE, AT_TCP_CLOSE_LENGTH);

    if(status == ESP32_TASK_STARTED) {
        client->connection_state = SOCKET_DISCONNECTING_SEND;
        return SOCKET_TASK_STARTED;
    } else if(status == ESP32_TASK_BUSY) {
        return SOCKET_TASK_BUSY;
    } else {
        return SOCKET_TASK_REJECTED;
    }
}

bool socket_is_connected(const SocketClient *client)
{
    if(!client) return false;

    return client->connection_state == SOCKET_CONNECTED;
}

SocketTaskStatus socket_send(SocketClient *client, const Packet *packet)
{
    if(!client || !packet || client->state != SOCKET_IDLE) return SOCKET_TASK_REJECTED;
    if(!socket_is_connected(client)) {
        return SOCKET_TASK_REJECTED;
    }

    bool converted = packet_to_bytes(packet, client->send_buffer, MAX_BUFFER_LENGTH, &client->send_length);
    if(!converted) return SOCKET_TASK_REJECTED;

    Esp32TaskStatus status = esp32_send_binary(client->esp32, client->send_buffer, client->send_length);
    if(status == ESP32_TASK_STARTED) {
        client->resend_counter = 0;
        client->state = SOCKET_SENDING;
        return SOCKET_TASK_STARTED;
    } else if(status == ESP32_TASK_BUSY) {
        return SOCKET_TASK_BUSY;
    } else {
        return SOCKET_TASK_REJECTED;
    }
}

SocketTaskStatus socket_receive(SocketClient *client, Packet *packet)
{
    if(!client || !packet || client->state != SOCKET_IDLE) return SOCKET_TASK_REJECTED;
    if(!socket_is_connected(client)) {
        return SOCKET_TASK_REJECTED;
    }

    Esp32TaskStatus status = esp32_receive_bin_response(client->esp32);
    if(status == ESP32_TASK_STARTED) {
        client->state = SOCKET_RECEIVING;
        return SOCKET_TASK_STARTED;
    } else if(status == ESP32_TASK_BUSY) {
        return SOCKET_TASK_BUSY;
    } else {
        return SOCKET_TASK_REJECTED;
    }
}
