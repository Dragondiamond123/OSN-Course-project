#ifndef PROTOCOL_H
#define PROTOCOL_H

#include "common.h"

// Message Structure
typedef struct {
    int type;
    int error_code;
    char username[MAX_USERNAME_LEN];
    char filename[MAX_FILENAME_LEN];
    char data[MAX_CONTENT_LEN];
    int data_len;
    int flags;  // For various flags like -a, -l in VIEW
    int sentence_num;
    int word_index;
    char client_ip[INET_ADDRSTRLEN];
    int client_port;
    int ss_port;
} Message;

// Storage Server Info
typedef struct StorageServerInfo {
    int id;
    char ip[INET_ADDRSTRLEN];
    int nm_port;
    int client_port;
    int socket_fd;
    int is_active;
    char** file_list;
    int file_count;
    time_t last_heartbeat;
    pthread_mutex_t lock;
    struct StorageServerInfo* next;
} StorageServerInfo;

// File Metadata
typedef struct FileMetadata {
    char filename[MAX_FILENAME_LEN];
    char owner[MAX_USERNAME_LEN];
    time_t created;
    time_t last_modified;
    time_t last_accessed;
    char last_accessed_by[MAX_USERNAME_LEN];
    long size;
    int word_count;
    int char_count;
    int ss_id;  // Primary storage server ID
    struct AccessControl* acl;
    struct FileMetadata* next;
} FileMetadata;

// Access Control List
typedef struct AccessControl {
    char username[MAX_USERNAME_LEN];
    int permissions;  // PERM_READ, PERM_WRITE, PERM_READWRITE
    struct AccessControl* next;
} AccessControl;

// Client Info
typedef struct ClientInfo {
    char username[MAX_USERNAME_LEN];
    char ip[INET_ADDRSTRLEN];
    int nm_port;
    int ss_port;
    int socket_fd;
    time_t connected_at;
    struct ClientInfo* next;
} ClientInfo;

// Function declarations for protocol handling
int send_message(int socket_fd, Message* msg);
int receive_message(int socket_fd, Message* msg);
void init_message(Message* msg);
void copy_message(Message* dest, Message* src);

#endif // PROTOCOL_H
