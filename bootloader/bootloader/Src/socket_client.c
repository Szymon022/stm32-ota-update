#include "socket_client.h"
#include "esp32.h"
#include "packet.h"
#include "packet_defs.h"
#include <stdint.h>
#include <string.h>

#define AT_TCP_CONNECT(ip, port) "AT+CIPSTART=\"TCP\",\"%s\",%s\r\n", (ip), (port)
#define AT_TCP_CLOSE "AT+CIPCLOSE=0\r\n"
#define AT_TCP_CLOSE_LENGTH sizeof(AT_TCP_CLOSE)

static void ipd_callback(uint8_t *data, uint16_t length, void *context)
{
    //append incoming bytes to framer
}

static void network_callback(Esp32NetworkEvent event, void *context)
{
    if(!context) return;

    SocketClient *client = context;

    if(event == ESP32_TCP_CONNECTED) {
        client->connection_state = SOCKET_CONNECTED;
    } else if(event == ESP32_TCP_DISCONNECTED) {
        client->connection_state = SOCKET_DISCONNECTED;
    } else if(event == ESP32_WIFI_DISCONNECTED) {
        client->connection_state = SOCKET_DISCONNECTED;
    }
}

static void on_connect_response(Esp32Status status, uint8_t *response, uint16_t response_length, void *context)
{
    if(!context) return;
    SocketClient *client = context;

    if(status == ESP32_OK) {
        client->connection_state = SOCKET_CONNECTED;      
    } else {
        client->connection_state = SOCKET_DISCONNECTED;
    }
}

static void on_disconnect_response(Esp32Status status, uint8_t *response, uint16_t response_length, void *context)
{
    if(!context) return;
    SocketClient *client = context;

    // ESP32_ERROR -> closing closed connection
    // ESP32_OK -> disconnected
    // ESP32_OVERFLOW -> assume disconected
    // ESP32_TIEOUT -> esp32 is disconnected anyway
    client->connection_state = SOCKET_DISCONNECTED;
}

bool socket_init(SocketClient *client, Esp32 *esp32)
{
    if(!client || !esp32) return false;

    client->esp32 = esp32;
    client->esp32->ipd_callback = ipd_callback;
    client->esp32->network_callback = network_callback;
    client->esp32->context = client;

    client->sequence_number = 0;
    client->last_received_sequence_number = -1;
    client->last_send_sequence_number = -1;
    client->send_length = 0;
    memset(&client->received_packet, 0, sizeof(client->received_packet));

    client->response_length = 0;
    client->response_status = SOCKET_STATUS_UNAVAILABLE;
    client->response_cached = false;

    client->status_length = 0;

    client->resend_counter = 0;

    client->connection_state = SOCKET_DISCONNECTED;
    client->state = SOCKET_IDLE;

    return true;
}

static void send_status_packet(SocketClient *client, PacketType type, uint8_t sequence_number, SocketState on_error, SocketState on_success) 
{
    Packet resend_packet;
    if(!packet_create_status(&resend_packet, type, sequence_number)) {
        client->state = on_error;
        return;
    }

    if(!packet_to_bytes(&resend_packet, client->status_buffer, sizeof(client->status_buffer), &client->status_length)) {
        client->state = on_error;
        return;
    }

    Esp32TaskStatus status = esp32_send_binary_async(client->esp32, client->status_buffer, client->status_length, 5000);
    if(status == ESP32_TASK_STARTED) {
        client->state = SOCKET_SENDING_STATUS;
        client->on_status_send = on_success;
    } else if(status == ESP32_TASK_REJECTED) {
        client->state = on_error;
    }
}

static void handle_connected_state(SocketClient *client)
{
    if(!client || !socket_is_connected(client)) return;

    switch(client->state) {
        case SOCKET_SENDING:
        {
            // just wait for send completion
            break;
            // Esp32SendStatus send_status;
            // if(!esp32_is_send_complete(client->esp32, &send_status)) {
            //     break;
            // }
            //
            // if(send_status != ESP32_SEND_OK) {
            //     client->state = SOCKET_IDLE;
            //     break;
            // }
            //
            // Esp32TaskStatus status = esp32_receive_bin_response_async(client->esp32, 5000);
            //
            // if(status == ESP32_TASK_STARTED) {
            //     client->state = SOCKET_RECEIVING_STATUS;
            //     break;
            // } else if(status == ESP32_TASK_BUSY) {
            //     break;
            // } else {
            //     client->state = SOCKET_IDLE;
            //     break;
            // }
            // break;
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

            esp32_get_response(client->esp32, client->response_buffer, sizeof(client->response_buffer), &client->response_length);

            client->state = SOCKET_PROCESSING_STATUS;
            break;
        }

        case SOCKET_PROCESSING_STATUS:
        {
            Packet *packet = &client->received_packet;
            bool is_crc_valid = packet_verify_crc(packet);

            if(!is_crc_valid || (is_crc_valid && packet->type == RESEND)) {
                if(client->resend_counter > MAX_RESEND_COUNT) {
                    client->state = SOCKET_IDLE;
                    break;
                }
                client->state = SOCKET_STARTING_RESEND;
                break;
            } 

            if(packet->type != ACK) {
                // At this stage the only valid server reponse is ACK. RESEND was handled above.
                // Give server a chance to send valid packet status
                // There might be a situation where ACK was lost and server sent DATA. This is valid.
                if(packet->type == DATA) {
                    if (packet->sequence_number == client->last_received_sequence_number) {
                        // Server is stuck waiting for our old ACK.
                        // Send the ACK to unstuck it, then resend our pending DATA packet.
                        send_status_packet(client, ACK, packet->sequence_number, /*on_error=*/SOCKET_IDLE,/*on_success=*/SOCKET_STARTING_RESEND);
                    } else {
                        // Server sent NEW data, pending send was successful.
                        client->last_received_sequence_number = packet->sequence_number;
                        send_status_packet(client, ACK, packet->sequence_number, /*on_error=*/SOCKET_IDLE, /*on_success=*/SOCKET_IDLE);
                        client->response_cached = true;
                        client->response_status = SOCKET_STATUS_OK;
                    }
                    break;
                }
                client->state = SOCKET_RECEIVING_STATUS;
                break;
            }

            if(packet->sequence_number == client->last_send_sequence_number) {
                // server ACK what we send. Transition to idle 
                client->state = SOCKET_IDLE;
            } else {
                // server ACK some other packet. Ignore it, and receive status again
                client->state = SOCKET_RECEIVING_STATUS;
            }

            break;
        }

        case SOCKET_STARTING_RESEND:
        {
            Esp32TaskStatus status = esp32_send_binary_async(client->esp32, client->send_buffer, client->send_length, 5000);
            if(status == ESP32_TASK_STARTED) {
                client->state = SOCKET_SENDING;
                client->resend_counter++;
            } else if(status == ESP32_TASK_REJECTED) {
                client->state = SOCKET_IDLE; 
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

            esp32_get_response(client->esp32, client->response_buffer, sizeof(client->response_buffer), &client->response_length);

            if(!packet_from_bytes(client->response_buffer, client->response_length, &client->received_packet)) {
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
                send_status_packet(client, RESEND, 0, /*on_error=*/SOCKET_IDLE, /*on_success=*/SOCKET_START_RECEIVING);
                break;
            } 

            if(packet->type != DATA) {
                // At this point only DATA and CMD are valid, but ONLY DATA is supported by now.
                // Transition to RECEIVE to have a chance of receiving valid packet.
                client->state = SOCKET_START_RECEIVING;
                break;
            }

            // Hadling reception of old packet: server didn't get last ACK - resend it with exact same sequence number.
            if(packet->sequence_number == client->last_received_sequence_number) {
                send_status_packet(client, ACK, packet->sequence_number, /*on_error*/SOCKET_IDLE, /*on_success*/SOCKET_START_RECEIVING);
                break;
            }

            // Got the packet we wanted - send ack with received sequence number
            client->last_received_sequence_number = packet->sequence_number;
            send_status_packet(client, ACK, packet->sequence_number, /*on_error*/SOCKET_IDLE, /*on_success*/SOCKET_IDLE);
            client->response_status = SOCKET_STATUS_OK;
            break;
        }
        
        case SOCKET_SENDING_STATUS:
        {
            Esp32SendStatus send_status;
            if(!esp32_is_send_complete(client->esp32, &send_status)) {
                break;
            }

            if(send_status != ESP32_SEND_OK) {
                client->state = SOCKET_IDLE;
                break;
            }

            client->state = client->on_status_send;

            break;
        }
        
        case SOCKET_START_RECEIVING:
        {
            Esp32TaskStatus status = esp32_receive_bin_response_async(client->esp32, 5000);

            if(status == ESP32_TASK_STARTED) {
                client->state = SOCKET_RECEIVING;
            } else if(status == ESP32_TASK_REJECTED) {
                client->state = SOCKET_IDLE;
            }
            break;
        }

        default:
        {
            client->state = SOCKET_IDLE;
            break;
        }
    }
    esp32_tick(client->esp32);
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

    Esp32TaskStatus status = esp32_receive_at_response_async(client->esp32, 5000);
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
    client->last_received_sequence_number = -1;
    client->last_send_sequence_number = -1;
    client->sequence_number = 0;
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

        case SOCKET_CONNECTING:
            break;

        case SOCKET_DISCONNECTING:
            break;

        default:
            break;
    }
    esp32_tick(client->esp32);
}

SocketTaskStatus socket_connect(SocketClient *client, const char *ip, const char *port)
{
    if(!client || !ip || !port) return SOCKET_TASK_REJECTED;
    if(client->state != SOCKET_IDLE || socket_is_connected(client)) return SOCKET_TASK_REJECTED;

    uint16_t length = snprintf((char *)client->send_buffer, sizeof(client->send_buffer), AT_TCP_CONNECT(ip, port));
    client->send_length = length;

    Esp32TaskStatus status = esp32_send_at_command_async(client->esp32, client->send_buffer, client->send_length, on_connect_response, 5000);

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

    Esp32TaskStatus status = esp32_send_at_command_async(client->esp32, (uint8_t *)AT_TCP_CLOSE, AT_TCP_CLOSE_LENGTH, on_disconnect_response, 5000);

    if(status == ESP32_TASK_STARTED) {
        client->connection_state = SOCKET_DISCONNECTING;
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

SocketTaskStatus socket_send(SocketClient *client, uint8_t *data, uint16_t length)
{
    if(!client || !data || length == 0) return SOCKET_TASK_REJECTED;
    if(!socket_is_connected(client)) {
        return SOCKET_TASK_REJECTED;
    }

    if(client->state != SOCKET_IDLE) return SOCKET_TASK_BUSY;

    Packet packet;
    if(!packet_create_data(&packet, data, length, client->sequence_number)) {
        return SOCKET_TASK_REJECTED;
    }

    if(!packet_to_bytes(&packet, client->send_buffer, MAX_BUFFER_LENGTH, &client->send_length)) {
        return SOCKET_TASK_REJECTED;
    }

    Esp32TaskStatus status = esp32_send_binary_async(client->esp32, client->send_buffer, client->send_length, 5000);
    if(status == ESP32_TASK_STARTED) {
        client->response_cached = false;
        client->response_status = SOCKET_STATUS_UNAVAILABLE;
        client->resend_counter = 0;
        client->last_send_sequence_number = client->sequence_number++;
        client->state = SOCKET_SENDING;
        return SOCKET_TASK_STARTED;
    } else if(status == ESP32_TASK_BUSY) {
        return SOCKET_TASK_BUSY;
    } else {
        return SOCKET_TASK_REJECTED;
    }
}

SocketTaskStatus socket_receive(SocketClient *client)
{
    if(!client) return SOCKET_TASK_REJECTED;

    if(!socket_is_connected(client)) {
        return SOCKET_TASK_REJECTED;
    }

    if(client->response_cached) {
        client->response_cached = false;
        return SOCKET_TASK_STARTED;
    }

    if(client->state != SOCKET_IDLE) return SOCKET_TASK_BUSY;

    Esp32TaskStatus status = esp32_receive_bin_response_async(client->esp32, 5000);
    if(status == ESP32_TASK_STARTED) {
        client->state = SOCKET_RECEIVING;
        return SOCKET_TASK_STARTED;
    } else if(status == ESP32_TASK_BUSY) {
        return SOCKET_TASK_BUSY;
    } else {
        return SOCKET_TASK_REJECTED;
    }
}
