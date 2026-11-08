#include "socket_client.h"
#include "esp32.h"
#include "framer.h"
#include "packet.h"
#include "packet_defs.h"
#include "stm32f4xx_hal.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define AT_TCP_CONNECT(ip, port) "AT+CIPSTART=\"TCP\",\"%s\",%s\r\n", (ip), (port)
#define AT_TCP_CLOSE "AT+CIPCLOSE=0\r\n"
#define AT_TCP_CLOSE_LENGTH (sizeof(AT_TCP_CLOSE) - 1)

static void socket_reset_session(SocketClient *client)
{
    framer_init(&client->framer);

    client->sequence_number = 0;
    client->last_received_sequence_number = -1;
    client->last_send_sequence_number = -1;
    client->send_length = 0;
    client->status_length = 0;
    client->resend_counter = 0;
    client->send_callback = NULL;
    memset(&client->received_packet, 0, sizeof(client->received_packet));

    client->state = SOCKET_IDLE;
}

static void ipd_callback(uint8_t *data, uint16_t length, void *context)
{
    if(!context) return;
    SocketClient *client = context;
    framer_feed_bytes(&client->framer, data, length);
}

static void set_connection_state(SocketClient *client, SocketConnectionState new_state)
{
    if(!client) return;

    if(client->connection_state != new_state) {
        client->connection_state = new_state;

        if(new_state == SOCKET_DISCONNECTED) {
            bool is_sending = client->state != SOCKET_IDLE && client->state != SOCKET_PROCESSING_RECEIVED_PACKET;
            if(is_sending && client->send_callback) {
                client->send_callback(SOCKET_STATUS_ERROR, client->context);
                client->send_callback = NULL;
            }
            client->state = SOCKET_IDLE;
        }

        if(!client->connection_callback) return;
        if(new_state == SOCKET_CONNECTED) {
            esp32_reset_rx(client->esp32);
            socket_reset_session(client);
            client->connection_callback(true, client->context);
        } else if(new_state == SOCKET_DISCONNECTED) {
            client->connection_callback(false, client->context);
        }
    }
}

static void network_callback(Esp32NetworkEvent event, void *context)
{
    if(!context) return;

    SocketClient *client = context;

    if(event == ESP32_TCP_CONNECTED) {
        set_connection_state(client, SOCKET_CONNECTED);
    } else if(event == ESP32_TCP_DISCONNECTED) {
        set_connection_state(client, SOCKET_DISCONNECTED);
    } else if(event == ESP32_WIFI_DISCONNECTED) {
        set_connection_state(client, SOCKET_DISCONNECTED);
    }
}

static void on_connect_response(Esp32Status status, uint8_t *response, uint16_t response_length, void *context)
{
    if(!context) return;
    SocketClient *client = context;

    if(status == ESP32_OK) {
        set_connection_state(client, SOCKET_CONNECTED);
    } else {
        set_connection_state(client, SOCKET_DISCONNECTED);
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
    set_connection_state(client, SOCKET_DISCONNECTED);
}

static void on_send(Esp32Status status, uint8_t *data, uint16_t length, void *context)
{
    (void)data;
    (void)length;

    if(!context) return;
    SocketClient *client = context;

    if(status == ESP32_OK) {
        client->last_send_timestamp_ms = HAL_GetTick();
        client->state = SOCKET_RECEIVING_STATUS;
    } else {
        // connection probably dropped. network_callback will handle that if that's the case
        if(client->send_callback) {
            if(status == ESP32_TIMEOUT) {
                client->send_callback(SOCKET_STATUS_TIMEOUT, client->context);
            } else if(status == ESP32_ERROR) {
                client->send_callback(SOCKET_STATUS_ERROR, client->context);
            } else if(status == ESP32_OVERFLOW) {
                client->send_callback(SOCKET_STATUS_OVERFLOW, client->context);
            }
            client->send_callback = NULL;
        }
        client->state = SOCKET_IDLE;
    }
}

static void on_send_status_packet(Esp32Status status, uint8_t *data, uint16_t length, void *context)
{
    (void)data;
    (void)length;

    if(!context) return;
    SocketClient *client = context;

    if(status == ESP32_OK) {
        client->state = client->on_status_send;
    } else {
        client->state = SOCKET_IDLE;
    }
}

bool socket_init(SocketClient *client, Esp32 *esp32, SocketConnectionCallback conenction_callback, SocketClientDataReceived data_callback, void *context)
{
    if(!client || !esp32) return false;

    if(!framer_init(&client->framer)) return false;

    client->esp32 = esp32;
    client->esp32->ipd_callback = ipd_callback;
    client->esp32->network_callback = network_callback;
    client->esp32->context = client;

    client->context = context;
    client->connection_callback = conenction_callback;
    client->data_callback = data_callback;

    client->sequence_number = 0;
    client->last_received_sequence_number = -1;
    client->last_send_sequence_number = -1;
    client->send_length = 0;
    memset(&client->received_packet, 0, sizeof(client->received_packet));

    client->send_callback = NULL;
    client->status_length = 0;

    client->resend_counter = 0;

    client->connection_state = SOCKET_DISCONNECTED;
    client->state = SOCKET_IDLE;

    return true;
}

static bool send_status_packet(SocketClient *client, PacketType type, uint8_t sequence_number, SocketState on_success) 
{
    Packet resend_packet;
    if(!packet_create_status(&resend_packet, type, sequence_number)) {
        client->state = SOCKET_IDLE;
        return false;
    }

    if(!packet_to_bytes(&resend_packet, client->status_buffer, sizeof(client->status_buffer), &client->status_length)) {
        client->state = SOCKET_IDLE;
        return false;
    }

    Esp32TaskStatus status = esp32_send_binary_async(client->esp32, client->status_buffer, client->status_length, on_send_status_packet, 5000);
    if(status == ESP32_TASK_STARTED) {
        client->state = SOCKET_SENDING;
        client->on_status_send = on_success;
        return true;
    } else if(status == ESP32_TASK_REJECTED) {
        client->state = SOCKET_IDLE;
    }
    return false;
}

static void handle_connected_state(SocketClient *client)
{
    if(!client || !socket_is_connected(client)) return;

    switch(client->state) {
        case SOCKET_IDLE:
        {
            if(framer_get_packet(&client->framer, &client->received_packet)) {
                if(client->received_packet.type == DATA) {
                    client->state = SOCKET_PROCESSING_RECEIVED_PACKET;
                } else {
                    framer_consume_packet(&client->framer);
                }
            }
            break;
        }

        case SOCKET_SENDING:
            // just wait for send completion
            break;
        
        case SOCKET_RECEIVING_STATUS:
        {
            if(framer_get_packet(&client->framer, &client->received_packet)) {
                client->state = SOCKET_PROCESSING_STATUS;
                break;
            }

            if(HAL_GetTick() - client->last_send_timestamp_ms > 5000) {
                if(client->resend_counter < MAX_RESEND_COUNT) {
                    client->state = SOCKET_STARTING_RESEND;
                } else {
                    if(client->send_callback) {
                        client->send_callback(SOCKET_STATUS_TIMEOUT, client->context);
                        client->send_callback = NULL;
                    }
                    client->state = SOCKET_IDLE;
                    set_connection_state(client, SOCKET_DISCONNECTED);
                }
            }

            break;
        }

        case SOCKET_PROCESSING_STATUS:
        {
            Packet *packet = &client->received_packet;
            bool is_crc_valid = packet_verify_crc(packet);

            if(!is_crc_valid || (is_crc_valid && packet->type == RESEND)) {
                if(client->resend_counter > MAX_RESEND_COUNT) {
                    if(client->send_callback) {
                        client->send_callback(SOCKET_STATUS_TIMEOUT, client->context);
                        client->send_callback = NULL;
                    }
                    client->state = SOCKET_IDLE;
                    break;
                }
                framer_consume_packet(&client->framer);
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
                        if(!send_status_packet(client, ACK, packet->sequence_number, SOCKET_STARTING_RESEND)) break;
                    } else {
                        // Server sent NEW data, pending send was successful.
                        if(!send_status_packet(client, ACK, packet->sequence_number, SOCKET_IDLE)) break;

                        client->last_received_sequence_number = packet->sequence_number;

                        if(client->send_callback) {
                            client->send_callback(SOCKET_STATUS_OK, client->context);
                            client->send_callback = NULL;
                        }

                        if(client->data_callback) {
                            client->data_callback(SOCKET_STATUS_OK, packet->data, packet->length, client->context);
                        }
                    }
                    framer_consume_packet(&client->framer);
                    break;
                }
                client->state = SOCKET_RECEIVING_STATUS;
                framer_consume_packet(&client->framer);
                break;
            }

            if(packet->sequence_number == client->last_send_sequence_number) {
                // server ACK what we send. Transition to idle 
                if(client->send_callback) {
                    client->send_callback(SOCKET_STATUS_OK, client->context);
                    client->send_callback = NULL;
                }
                client->state = SOCKET_IDLE;
            } else {
                // server ACK some other packet. Ignore it, and receive status again
                client->state = SOCKET_RECEIVING_STATUS;
            }
            framer_consume_packet(&client->framer);

            break;
        }

        case SOCKET_STARTING_RESEND:
        {
            Esp32TaskStatus status = esp32_send_binary_async(client->esp32, client->send_buffer, client->send_length, on_send, 5000);
            if(status == ESP32_TASK_STARTED) {
                client->state = SOCKET_SENDING;
                client->resend_counter++;
            } else if(status == ESP32_TASK_REJECTED) {
                if(client->send_callback) {
                    client->send_callback(SOCKET_STATUS_ERROR, client->context);
                    client->send_callback = NULL;
                }
                client->state = SOCKET_IDLE; 
            }
            break;
        }

        case SOCKET_PROCESSING_RECEIVED_PACKET:
        {
            Packet *packet = &client->received_packet;
            if(!packet_verify_crc(packet)) {
                if(!send_status_packet(client, RESEND, 0, SOCKET_IDLE)) break;
                framer_consume_packet(&client->framer);
                break;
            } 

            if(packet->type != DATA) {
                // At this point only DATA and CMD are valid, but ONLY DATA is supported by now.
                // Transition to IDLE to have a chance of receiving valid packet.
                client->state = SOCKET_IDLE;
                framer_consume_packet(&client->framer);
                break;
            }

            if(packet->sequence_number == client->last_received_sequence_number) {
                // Handling reception of old packet: server didn't get last ACK - resend it with exact same sequence number.
                if(!send_status_packet(client, ACK, packet->sequence_number, SOCKET_IDLE)) break;
            } else {
                // Got the packet we wanted - send ack with received sequence number
                if(!send_status_packet(client, ACK, packet->sequence_number, SOCKET_IDLE)) break;
                client->last_received_sequence_number = packet->sequence_number;
                if(client->data_callback) {
                    client->data_callback(SOCKET_STATUS_OK, packet->data, packet->length, client->context);
                }
            }
            framer_consume_packet(&client->framer);
            break;
        }

        default:
            break;
    }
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
    if(socket_is_connected(client)) return SOCKET_TASK_REJECTED;
    if(client->state != SOCKET_IDLE) return SOCKET_TASK_BUSY;

    uint16_t length = snprintf((char *)client->send_buffer, sizeof(client->send_buffer), AT_TCP_CONNECT(ip, port));
    client->send_length = length;

    Esp32TaskStatus status = esp32_send_at_command_async(client->esp32, client->send_buffer, client->send_length, on_connect_response, 5000);

    if(status == ESP32_TASK_STARTED) {
        client->connection_state = SOCKET_CONNECTING;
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
    if(!socket_is_connected(client)) return SOCKET_TASK_REJECTED;
    if(client->state != SOCKET_IDLE) return SOCKET_TASK_BUSY;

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

SocketTaskStatus socket_send(SocketClient *client, uint8_t *data, uint16_t length, SocketClientSendCallback callback)
{
    if(!client || !data || length == 0 || !callback) return SOCKET_TASK_REJECTED;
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

    Esp32TaskStatus status = esp32_send_binary_async(client->esp32, client->send_buffer, client->send_length, on_send, 5000);
    if(status == ESP32_TASK_STARTED) {
        client->send_callback = callback;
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

