#include "../include/common.h"
#include "../include/protocol.h"
#include "../include/file_manager.h"
#include <signal.h>
#include <stdarg.h>
//---------------------------------------------------------llm code starts here ---------------------------------------------------------
// Storage Server State
typedef struct {
    int nm_fd;  // Connection to Name Server
    int client_server_fd;  // Server socket for clients
    int ss_id;
    char nm_ip[INET_ADDRSTRLEN];
    int nm_port;
    int client_port;
    FileManager* file_manager;
    int running;
} StorageServer;

StorageServer ss;

// Function declarations
void* handle_client_connection(void* arg);
void handle_client_request(int client_fd, Message* msg);
int register_with_name_server();
void log_to_file(const char* format, ...);

// Utility: Count words in a string
static int count_words(const char* s) {
    if (!s) return 0;
    int count = 0, in_word = 0;
    for (const char* p = s; *p; p++) {
        if (isspace(*p)) {
            in_word = 0;
        } else if (!in_word) {
            in_word = 1;
            count++;
        }
    }
    return count;
}

// Initialize storage server
void init_storage_server(const char* nm_ip, int nm_port, int client_port, const char* storage_path) {
    memset(&ss, 0, sizeof(StorageServer));
    strncpy(ss.nm_ip, nm_ip, INET_ADDRSTRLEN - 1);
    ss.nm_port = nm_port;
    ss.client_port = client_port;
    ss.file_manager = create_file_manager(storage_path);
    ss.running = 1;
    ss.ss_id = -1;
    
    LOG_INFO("Storage Server initialized");
}

// Log to file
void log_to_file(const char* format, ...) {
    FILE* log_file = fopen("logs/storage_server.log", "a");
    if (!log_file) return;
    
    time_t now = time(NULL);
    struct tm* tm_info = localtime(&now);
    char timestamp[26];
    strftime(timestamp, 26, "%Y-%m-%d %H:%M:%S", tm_info);
    
    fprintf(log_file, "[%s] ", timestamp);
    
    va_list args;
    va_start(args, format);
    vfprintf(log_file, format, args);
    va_end(args);
    
    fprintf(log_file, "\n");
    fclose(log_file);
}

// Create server socket
int create_server_socket(int port) {
    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd < 0) {
        LOG_ERROR("Socket creation failed: %s", strerror(errno));
        return -1;
    }
    
    int opt = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    
    struct sockaddr_in address;
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;
    address.sin_port = htons(port);
    
    if (bind(server_fd, (struct sockaddr*)&address, sizeof(address)) < 0) {
        LOG_ERROR("Bind failed: %s", strerror(errno));
        close(server_fd);
        return -1;
    }
    
    if (listen(server_fd, 10) < 0) {
        LOG_ERROR("Listen failed: %s", strerror(errno));
        close(server_fd);
        return -1;
    }
    
    LOG_INFO("Client server socket created on port %d", port);
    return server_fd;
}

// Register with Name Server
int register_with_name_server() {
    ss.nm_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (ss.nm_fd < 0) {
        LOG_ERROR("Failed to create socket for NM connection");
        return -1;
    }
    
    struct sockaddr_in nm_addr;
    nm_addr.sin_family = AF_INET;
    nm_addr.sin_port = htons(ss.nm_port);
    
    if (inet_pton(AF_INET, ss.nm_ip, &nm_addr.sin_addr) <= 0) {
        LOG_ERROR("Invalid NM IP address");
        close(ss.nm_fd);
        return -1;
    }
    
    if (connect(ss.nm_fd, (struct sockaddr*)&nm_addr, sizeof(nm_addr)) < 0) {
        LOG_ERROR("Failed to connect to Name Server: %s", strerror(errno));
        close(ss.nm_fd);
        return -1;
    }
    
    // Build file list from storage path
    char file_list_buf[MAX_CONTENT_LEN];
    file_list_buf[0] = '\0';
    DIR* dir = opendir(ss.file_manager->storage_path);
    if (dir) {
        struct dirent* ent;
        while ((ent = readdir(dir)) != NULL) {
            if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
            strncat(file_list_buf, ent->d_name, sizeof(file_list_buf) - strlen(file_list_buf) - 2);
            strncat(file_list_buf, "\n", sizeof(file_list_buf) - strlen(file_list_buf) - 1);
        }
        closedir(dir);
    }

    // Send registration message
    Message reg_msg;
    init_message(&reg_msg);
    reg_msg.type = MSG_SS_REGISTER;
    
    // Get local IP from the socket connected to NM
    struct sockaddr_in local_addr;
    socklen_t addr_len = sizeof(local_addr);
    if (getsockname(ss.nm_fd, (struct sockaddr*)&local_addr, &addr_len) == 0) {
        inet_ntop(AF_INET, &local_addr.sin_addr, reg_msg.client_ip, INET_ADDRSTRLEN);
    } else {
        // Fallback to 127.0.0.1
        strncpy(reg_msg.client_ip, "127.0.0.1", INET_ADDRSTRLEN - 1);
    }
    
    reg_msg.client_port = ss.nm_port;
    reg_msg.ss_port = ss.client_port;
    strncpy(reg_msg.data, file_list_buf, MAX_CONTENT_LEN - 1);
    reg_msg.data_len = strlen(reg_msg.data);
    
    if (send_message(ss.nm_fd, &reg_msg) < 0) {
        LOG_ERROR("Failed to send registration message");
        close(ss.nm_fd);
        return -1;
    }
    
    // Wait for acknowledgment
    Message ack_msg;
    if (receive_message(ss.nm_fd, &ack_msg) < 0) {
        LOG_ERROR("Failed to receive registration acknowledgment");
        close(ss.nm_fd);
        return -1;
    }
    
    if (ack_msg.type == MSG_ACK && ack_msg.error_code == SUCCESS) {
        ss.ss_id = ack_msg.flags;
        LOG_INFO("Registered with Name Server, assigned ID: %d", ss.ss_id);
        log_to_file("Registered with NM, ID=%d", ss.ss_id);
        return 0;
    }
    
    LOG_ERROR("Registration failed");
    close(ss.nm_fd);
    return -1;
}

// Handle CREATE file request
void handle_create_request(int fd, Message* msg) {
    LOG_INFO("CREATE request from NM: file=%s, owner=%s", msg->filename, msg->username);
    log_to_file("CREATE request: file=%s owner=%s", msg->filename, msg->username);
    
    Message response;
    init_message(&response);
    response.type = MSG_ACK;
    
    int result = file_create(ss.file_manager, msg->filename, msg->username);
    response.error_code = result;
    
    if (result == SUCCESS) {
        snprintf(response.data, MAX_CONTENT_LEN, "File created successfully");
        LOG_INFO("File created successfully: %s by %s", msg->filename, msg->username);
        log_to_file("CREATE success: file=%s owner=%s", msg->filename, msg->username);
    } else {
        snprintf(response.data, MAX_CONTENT_LEN, "Failed to create file: %s", 
                get_error_string(result));
        LOG_ERROR("File creation failed: %s (error: %s)", msg->filename, get_error_string(result));
    }
    
    send_message(fd, &response);
    LOG_INFO("Sent ACK to NM for CREATE %s (status: %s)", msg->filename, 
             result == SUCCESS ? "SUCCESS" : "FAILED");
}

// Handle DELETE file request
void handle_delete_request(int fd, Message* msg) {
    LOG_INFO("DELETE request: file=%s", msg->filename);
    log_to_file("DELETE file=%s user=%s", msg->filename, msg->username);
    
    Message response;
    init_message(&response);
    response.type = MSG_ACK;
    
    int result = file_delete(ss.file_manager, msg->filename);
    response.error_code = result;
    
    if (result == SUCCESS) {
        snprintf(response.data, MAX_CONTENT_LEN, "File deleted successfully");
        LOG_INFO("File deleted: %s", msg->filename);
    } else {
        snprintf(response.data, MAX_CONTENT_LEN, "Failed to delete file: %s",
                get_error_string(result));
    }
    
    send_message(fd, &response);
}

// Handle READ file request
void handle_read_request(int client_fd, Message* msg) {
    LOG_INFO("READ request from %s for file=%s", msg->username, msg->filename);
    log_to_file("READ request: file=%s user=%s", msg->filename, msg->username);
    
    Message response;
    init_message(&response);
    response.type = MSG_FILE_CONTENT;
    
    char* content = file_read(ss.file_manager, msg->filename);
    if (content) {
        response.error_code = SUCCESS;
        strncpy(response.data, content, MAX_CONTENT_LEN - 1);
        response.data_len = strlen(content);
        int content_len = strlen(content);
        free(content);
        LOG_INFO("File read successfully: %s by %s (%d bytes)", msg->filename, msg->username, content_len);
    } else {
        response.error_code = ERR_FILE_NOT_FOUND;
        snprintf(response.data, MAX_CONTENT_LEN, "File not found");
        LOG_ERROR("File not found: %s (requested by %s)", msg->filename, msg->username);
    }
    
    send_message(client_fd, &response);
    LOG_INFO("Sent response to %s for READ %s", msg->username, msg->filename);
}

// Handle STREAM file request
void handle_stream_request(int client_fd, Message* msg) {
    LOG_INFO("STREAM request from %s for file=%s", msg->username, msg->filename);
    log_to_file("STREAM request: file=%s user=%s", msg->filename, msg->username);
    
    char* content = file_read(ss.file_manager, msg->filename);
    if (!content) {
        Message response;
        init_message(&response);
        response.type = MSG_ERROR;
        response.error_code = ERR_FILE_NOT_FOUND;
        send_message(client_fd, &response);
        return;
    }
    
    // Parse into words and stream
    char** words;
    int word_count = parse_words(content, &words);
    
    for (int i = 0; i < word_count; i++) {
        Message word_msg;
        init_message(&word_msg);
        word_msg.type = MSG_FILE_CONTENT;
        word_msg.error_code = SUCCESS;
        strncpy(word_msg.data, words[i], MAX_CONTENT_LEN - 1);
        
        if (send_message(client_fd, &word_msg) < 0) {
            LOG_ERROR("Client disconnected during streaming");
            break;
        }
        
        usleep(STREAM_DELAY_US);  // 0.1 second delay
    }
    
    // Send STOP message
    Message stop_msg;
    init_message(&stop_msg);
    stop_msg.type = MSG_STOP;
    send_message(client_fd, &stop_msg);
    
    free_words(words, word_count);
    free(content);
    LOG_INFO("File streamed successfully: %s to %s (%d words)", msg->filename, msg->username, word_count);
}

// Handle WRITE file request
void handle_write_request(int client_fd, Message* msg) {
    LOG_INFO("WRITE request from %s for file=%s, sentence=%d", 
             msg->username, msg->filename, msg->sentence_num);
    log_to_file("WRITE request: file=%s sentence=%d user=%s", 
                msg->filename, msg->sentence_num, msg->username);

    // Lock sentence
    int result = file_lock_sentence(ss.file_manager, msg->filename, 
                                    msg->sentence_num, msg->username);

    Message response;
    init_message(&response);
    response.type = MSG_ACK;

    if (result != SUCCESS) {
        response.error_code = result;
        snprintf(response.data, MAX_CONTENT_LEN, "Failed to lock sentence: %s",
                get_error_string(result));
        send_message(client_fd, &response);
        LOG_ERROR("Failed to lock sentence %d in %s for %s: %s", 
                  msg->sentence_num, msg->filename, msg->username, get_error_string(result));
        return;
    }
    
    LOG_INFO("Sentence %d locked in %s for %s", msg->sentence_num, msg->filename, msg->username);

    // Load current content as session buffer and snapshot original
    char* session = file_read(ss.file_manager, msg->filename);
    if (!session) session = strdup("");
    char* original = strdup(session);

    // Send acknowledgment that sentence is locked
    response.error_code = SUCCESS;
    snprintf(response.data, MAX_CONTENT_LEN, "Sentence locked, ready for updates");
    send_message(client_fd, &response);

    int active_sentence = msg->sentence_num;

    // Helper lambdas via local functions
    while (1) {
        Message update_msg;
        if (receive_message(client_fd, &update_msg) < 0) {
            LOG_ERROR("Client disconnected during write");
            free(session); free(original);
            file_unlock_sentence(ss.file_manager, msg->filename, active_sentence, msg->username);
            return;
        }

        // Check for end of write
        if (strcmp(update_msg.data, "ETIRW") == 0) {
            break;
        }

        // Parse sentences from current session content
        char** sentences = NULL; int scount = parse_sentences(session, &sentences);
        
        // Special case: empty file - create first sentence as empty string
        if (scount == 0 && active_sentence == 0) {
            sentences = (char**)malloc(sizeof(char*));
            sentences[0] = strdup("");
            scount = 1;
        }
        
        // Check if sentence index is valid BEFORE allowing appending
        // active_sentence can be 0..scount-1 (existing) or scount (append new sentence)
        if (active_sentence < 0 || active_sentence > scount) {
            init_message(&response); response.type = MSG_ERROR; response.error_code = ERR_INVALID_INDEX;
            snprintf(response.data, MAX_CONTENT_LEN, "ERROR: Sentence index out of range.");
            send_message(client_fd, &response);
            if (sentences) free_sentences(sentences, scount);
            continue;
        }        // Special case: writing to new sentence (appending)
        if (active_sentence == scount) {
            // Expand sentences array to include new empty sentence
            sentences = (char**)realloc(sentences, (scount + 1) * sizeof(char*));
            sentences[scount] = strdup("");
            scount++;
        }

        // Apply update to selected sentence
        // Convert 1-based word index to 0-based insert position logic
        int widx = update_msg.word_index; // expect 1..words+1
        if (widx < 1) widx = 1;
        char* updated = apply_word_update(sentences[active_sentence], widx, update_msg.data);
        if (!updated) {
            init_message(&response); response.type = MSG_ERROR; response.error_code = ERR_INVALID_INDEX;
            send_message(client_fd, &response);
            free_sentences(sentences, scount);
            continue;
        }

        // Rebuild session content
        // After inserting content with delimiters, re-parse to get all sentences
        // But we need to preserve which sentence index we're working on
        free(session);
        
        // First, build the updated content
        size_t newcap = 0;
        for (int i = 0; i < scount; i++) {
            const char* part = (i == active_sentence) ? updated : sentences[i];
            newcap += strlen(part) + 2;  // +2 for space
        }
        
        char* rebuilt = (char*)malloc(newcap);
        rebuilt[0] = '\0';
        
        for (int i = 0; i < scount; i++) {
            const char* part = (i == active_sentence) ? updated : sentences[i];
            strcat(rebuilt, part);
            if (i < scount - 1) strcat(rebuilt, " ");
        }
        
        session = rebuilt;
        free(updated);
        free_sentences(sentences, scount);

        // Send acknowledgment after successful word update
        init_message(&response);
        response.type = MSG_ACK;
        response.error_code = SUCCESS;
        send_message(client_fd, &response);

        // Re-parse to keep active_sentence referring to same index
        // (we keep the same index as per spec examples)
    }

    // Commit atomically as a single operation with undo snapshot
    result = file_commit(ss.file_manager, msg->filename, session, 1);
    free(session); free(original);

    // Unlock sentence
    file_unlock_sentence(ss.file_manager, msg->filename, active_sentence, msg->username);

    // Send final response
    init_message(&response);
    response.type = MSG_ACK;
    response.error_code = result == SUCCESS ? SUCCESS : result;
    snprintf(response.data, MAX_CONTENT_LEN, result == SUCCESS ? "Write successful" : "Write failed: %s",
             result == SUCCESS ? "" : get_error_string(result));
    send_message(client_fd, &response);

    if (result == SUCCESS) {
        LOG_INFO("Write completed successfully: %s by %s", msg->filename, msg->username);
    } else {
        LOG_ERROR("Write failed: %s by %s (error: %s)", msg->filename, msg->username, get_error_string(result));
    }
    
    // Update metadata in Name Server if write was successful
    if (result == SUCCESS) {
        // Read file content to get accurate stats
        char* content = file_read(ss.file_manager, msg->filename);
        if (content) {
            Message update_msg;
            init_message(&update_msg);
            update_msg.type = MSG_UPDATE_METADATA;
            strncpy(update_msg.filename, msg->filename, MAX_FILENAME_LEN - 1);
            strncpy(update_msg.username, msg->username, MAX_USERNAME_LEN - 1);
            update_msg.data_len = strlen(content);
            update_msg.word_index = count_words(content);  // Use word_index for word_count
            update_msg.sentence_num = strlen(content);     // Use sentence_num for char_count
            
            // Send update to Name Server (non-blocking, fire and forget)
            send_message(ss.nm_fd, &update_msg);
            LOG_INFO("Sent metadata update to NM for file=%s (size=%d, words=%d, chars=%d)",
                     msg->filename, update_msg.data_len, update_msg.word_index, update_msg.sentence_num);
            free(content);
        }
    }
}

// Handle UNDO file request
void handle_undo_request(int fd, Message* msg) {
    LOG_INFO("UNDO request from %s for file=%s", msg->username, msg->filename);
    log_to_file("UNDO request: file=%s user=%s", msg->filename, msg->username);
    
    Message response;
    init_message(&response);
    response.type = MSG_ACK;
    
    int result = file_undo(ss.file_manager, msg->filename);
    response.error_code = result;
    
    if (result == SUCCESS) {
        snprintf(response.data, MAX_CONTENT_LEN, "Undo successful");
        LOG_INFO("Undo performed successfully on %s by %s", msg->filename, msg->username);
        
        // Send metadata update to NS after successful undo
        char* content = file_read(ss.file_manager, msg->filename);
        if (content) {
            Message update_msg;
            init_message(&update_msg);
            update_msg.type = MSG_UPDATE_METADATA;
            strncpy(update_msg.filename, msg->filename, MAX_FILENAME_LEN - 1);
            update_msg.data_len = strlen(content);
            update_msg.word_index = count_words(content);  // Use word_index for word_count
            update_msg.sentence_num = strlen(content);     // Use sentence_num for char_count
            
            // Send update to Name Server (non-blocking, fire and forget)
            send_message(ss.nm_fd, &update_msg);
            LOG_DEBUG("Sent metadata update to NS after UNDO: file=%s, size=%d, words=%d, chars=%d",
                     msg->filename, update_msg.data_len, update_msg.word_index, update_msg.sentence_num);
            free(content);
        }
    } else {
        snprintf(response.data, MAX_CONTENT_LEN, "Undo failed: %s",
                get_error_string(result));
    }
    
    send_message(fd, &response);
}

// Handle client request router
void handle_client_request(int client_fd, Message* msg) {
    switch (msg->type) {
        case MSG_READ_FILE:
            handle_read_request(client_fd, msg);
            break;
        case MSG_WRITE_FILE:
            handle_write_request(client_fd, msg);
            break;
        case MSG_STREAM_FILE:
            handle_stream_request(client_fd, msg);
            break;
        case MSG_UNDO_FILE:
            handle_undo_request(client_fd, msg);
            break;
        default:
            LOG_ERROR("Unknown message type: %d", msg->type);
            break;
    }
}

// Handle NM requests
void handle_nm_request(Message* msg) {
    switch (msg->type) {
        case MSG_CREATE_FILE:
            handle_create_request(ss.nm_fd, msg);
            break;
        case MSG_DELETE_FILE:
            handle_delete_request(ss.nm_fd, msg);
            break;
        case MSG_GET_FILE_STATS: {
            Message response;
            init_message(&response);
            response.type = MSG_ACK;
            
            char* content = file_read(ss.file_manager, msg->filename);
            if (content) {
                response.error_code = SUCCESS;
                response.data_len = strlen(content);
                response.word_index = count_words(content);
                response.sentence_num = strlen(content);
                free(content);
            } else {
                response.error_code = ERR_FILE_NOT_FOUND;
            }
            send_message(ss.nm_fd, &response);
            break;
        }
        default:
            LOG_ERROR("Unknown NM message type: %d", msg->type);
            break;
    }
}

// Thread to handle client connection
void* handle_client_connection(void* arg) {
    int client_fd = *(int*)arg;
    free(arg);
    
    Message msg;
    if (receive_message(client_fd, &msg) < 0) {
        LOG_ERROR("Failed to receive client request");
        close(client_fd);
        return NULL;
    }
    
    handle_client_request(client_fd, &msg);
    
    close(client_fd);
    return NULL;
}

// Thread to handle NM messages
void* handle_nm_messages(void* arg) {
    Message msg;
    
    while (ss.running) {
        if (receive_message(ss.nm_fd, &msg) < 0) {
            LOG_ERROR("Lost connection to Name Server");
            ss.running = 0;
            break;
        }
        
        handle_nm_request(&msg);
    }
    
    return NULL;
}

// Signal handler
void signal_handler(int signum) {
    if (signum == SIGINT || signum == SIGTERM) {
        LOG_INFO("Shutting down Storage Server...");
        ss.running = 0;
        // Force exit after brief cleanup
        exit(0);
    }
}

// Main function
int main(int argc, char* argv[]) {
    if (argc != 5) {
        fprintf(stderr, "Usage: %s <nm_ip> <nm_port> <client_port> <storage_path>\n", argv[0]);
        return 1;
    }
    
    char* nm_ip = argv[1];
    int nm_port = atoi(argv[2]);
    int client_port = atoi(argv[3]);
    char* storage_path = argv[4];
    
    // Setup signal handler
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);
    
    // Initialize storage server
    init_storage_server(nm_ip, nm_port, client_port, storage_path);
    
    // Register with Name Server
    if (register_with_name_server() < 0) {
        LOG_ERROR("Failed to register with Name Server");
        return 1;
    }
    
    printf("===========================================\n");
    printf("   Storage Server Started (ID: %d)\n", ss.ss_id);
    printf("   Client Port: %d\n", client_port);
    printf("   Storage Path: %s\n", storage_path);
    printf("===========================================\n");
    
    // Create client server socket
    ss.client_server_fd = create_server_socket(client_port);
    if (ss.client_server_fd < 0) {
        LOG_ERROR("Failed to create client server socket");
        return 1;
    }
    
    // Start thread for NM messages
    pthread_t nm_thread;
    pthread_create(&nm_thread, NULL, handle_nm_messages, NULL);
    
    // Accept client connections
    while (ss.running) {
        struct sockaddr_in client_addr;
        socklen_t addr_len = sizeof(client_addr);
        
        int* client_fd = malloc(sizeof(int));
        *client_fd = accept(ss.client_server_fd, (struct sockaddr*)&client_addr, &addr_len);
        
        if (*client_fd < 0) {
            if (ss.running) {
                LOG_ERROR("Accept failed: %s", strerror(errno));
            }
            free(client_fd);
            continue;
        }
        
        char client_ip[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &client_addr.sin_addr, client_ip, INET_ADDRSTRLEN);
        int client_port = ntohs(client_addr.sin_port);
        LOG_INFO("Client connected from %s:%d for file operation", client_ip, client_port);
        
        pthread_t thread;
        pthread_create(&thread, NULL, handle_client_connection, client_fd);
        pthread_detach(thread);
    }
    
    // Cleanup
    pthread_join(nm_thread, NULL);
    close(ss.client_server_fd);
    close(ss.nm_fd);
    file_manager_destroy(ss.file_manager);
    
    printf("\n[SS] Storage Server shut down gracefully\n");
    return 0;
}
//---------------------------------------------------------llm code ends here -----------------------------------------------------------

