#include "../include/protocol.h"
#include <sys/socket.h>
//---------------------------------------------------------llm code starts here ---------------------------------------------------------
// Initialize message with default values
void init_message(Message* msg) {
    memset(msg, 0, sizeof(Message));
    msg->type = 0;
    msg->error_code = SUCCESS;
    msg->data_len = 0;
    msg->flags = 0;
    msg->sentence_num = -1;
    msg->word_index = -1;
}

// Copy message
void copy_message(Message* dest, Message* src) {
    memcpy(dest, src, sizeof(Message));
}

// Send message over socket
int send_message(int socket_fd, Message* msg) {
    if (socket_fd < 0) {
        LOG_ERROR("Invalid socket fd: %d", socket_fd);
        return -1;
    }
    
    int total_sent = 0;
    int bytes_to_send = sizeof(Message);
    char* buffer = (char*)msg;
    
    while (total_sent < bytes_to_send) {
        int sent = send(socket_fd, buffer + total_sent, bytes_to_send - total_sent, 0);
        if (sent <= 0) {
            if (sent == 0) {
                LOG_ERROR("Connection closed while sending");
            } else {
                LOG_ERROR("Send error: %s", strerror(errno));
            }
            return -1;
        }
        total_sent += sent;
    }
    
    LOG_DEBUG("Sent message type %d, size %d bytes", msg->type, total_sent);
    return 0;
}

// Receive message from socket
int receive_message(int socket_fd, Message* msg) {
    if (socket_fd < 0) {
        LOG_ERROR("Invalid socket fd: %d", socket_fd);
        return -1;
    }
    
    int total_received = 0;
    int bytes_to_receive = sizeof(Message);
    char* buffer = (char*)msg;
    
    while (total_received < bytes_to_receive) {
        int received = recv(socket_fd, buffer + total_received, 
                           bytes_to_receive - total_received, 0);
        if (received <= 0) {
            if (received == 0) {
                LOG_ERROR("Connection closed while receiving");
            } else {
                LOG_ERROR("Receive error: %s", strerror(errno));
            }
            return -1;
        }
        total_received += received;
    }
    
    LOG_DEBUG("Received message type %d, size %d bytes", msg->type, total_received);
    return 0;
}
//---------------------------------------------------------llm code ends here -----------------------------------------------------------