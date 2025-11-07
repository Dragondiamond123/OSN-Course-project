#include "../include/common.h"
#include "../include/protocol.h"
#include <signal.h>
#include <ctype.h>

// Client State
typedef struct {
    int nm_fd;
    char username[MAX_USERNAME_LEN];
    char nm_ip[INET_ADDRSTRLEN];
    int nm_port;
    int running;
} Client;

Client client;

// Function declarations
void print_help();
void handle_command(char* command);
int connect_to_name_server();
int connect_to_storage_server(const char* ip, int port);
void cmd_view(char* args);
void cmd_create(char* filename);
void cmd_read(char* filename);
void cmd_write(char* filename, int sentence_num);
void cmd_delete(char* filename);
void cmd_info(char* filename);
void cmd_list();
void cmd_add_access(char* args);
void cmd_rem_access(char* filename, char* username);
void cmd_exec(char* filename);
void cmd_stream(char* filename);
void cmd_undo(char* filename);

// Initialize client
void init_client(const char* nm_ip, int nm_port) {
    memset(&client, 0, sizeof(Client));
    strncpy(client.nm_ip, nm_ip, INET_ADDRSTRLEN - 1);
    client.nm_port = nm_port;
    client.running = 1;
    
    // Ask for username
    printf("Enter username: ");
    fflush(stdout);
    fgets(client.username, MAX_USERNAME_LEN, stdin);
    char* newline = strchr(client.username, '\n');
    if (newline) *newline = '\0';
    
    LOG_INFO("Client initialized for user: %s", client.username);
}

// Connect to Name Server
int connect_to_name_server() {
    client.nm_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (client.nm_fd < 0) {
        LOG_ERROR("Failed to create socket");
        return -1;
    }
    
    struct sockaddr_in nm_addr;
    nm_addr.sin_family = AF_INET;
    nm_addr.sin_port = htons(client.nm_port);
    
    if (inet_pton(AF_INET, client.nm_ip, &nm_addr.sin_addr) <= 0) {
        LOG_ERROR("Invalid NM IP address");
        close(client.nm_fd);
        return -1;
    }
    
    if (connect(client.nm_fd, (struct sockaddr*)&nm_addr, sizeof(nm_addr)) < 0) {
        LOG_ERROR("Failed to connect to Name Server: %s", strerror(errno));
        close(client.nm_fd);
        return -1;
    }
    
    // Send registration
    Message reg_msg;
    init_message(&reg_msg);
    reg_msg.type = MSG_CLIENT_REGISTER;
    strncpy(reg_msg.username, client.username, MAX_USERNAME_LEN - 1);
    
    // Get local IP
    struct sockaddr_in local_addr;
    socklen_t addr_len = sizeof(local_addr);
    getsockname(client.nm_fd, (struct sockaddr*)&local_addr, &addr_len);
    inet_ntop(AF_INET, &local_addr.sin_addr, reg_msg.client_ip, INET_ADDRSTRLEN);
    
    reg_msg.client_port = ntohs(local_addr.sin_port);
    reg_msg.ss_port = 0;
    
    if (send_message(client.nm_fd, &reg_msg) < 0) {
        LOG_ERROR("Failed to send registration");
        close(client.nm_fd);
        return -1;
    }
    
    // Wait for acknowledgment
    Message ack_msg;
    if (receive_message(client.nm_fd, &ack_msg) < 0) {
        LOG_ERROR("Failed to receive registration ack");
        close(client.nm_fd);
        return -1;
    }
    
    if (ack_msg.error_code == SUCCESS) {
        LOG_INFO("Registered with Name Server");
        return 0;
    }
    
    LOG_ERROR("Registration failed");
    close(client.nm_fd);
    return -1;
}

// Connect to storage server
int connect_to_storage_server(const char* ip, int port) {
    int ss_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (ss_fd < 0) {
        LOG_ERROR("Failed to create socket for SS");
        return -1;
    }
    
    struct sockaddr_in ss_addr;
    ss_addr.sin_family = AF_INET;
    ss_addr.sin_port = htons(port);
    inet_pton(AF_INET, ip, &ss_addr.sin_addr);
    
    if (connect(ss_fd, (struct sockaddr*)&ss_addr, sizeof(ss_addr)) < 0) {
        LOG_ERROR("Failed to connect to Storage Server: %s", strerror(errno));
        close(ss_fd);
        return -1;
    }
    
    return ss_fd;
}

// VIEW command
void cmd_view(char* args) {
    Message msg;
    init_message(&msg);
    msg.type = MSG_VIEW_FILES;
    strncpy(msg.username, client.username, MAX_USERNAME_LEN - 1);
    
    // Parse flags
    msg.flags = 0;
    if (args) {
        if (strstr(args, "-a") || strstr(args, "a")) msg.flags |= 0x01;
        if (strstr(args, "-l") || strstr(args, "l")) msg.flags |= 0x02;
    }
    
    send_message(client.nm_fd, &msg);
    
    Message response;
    if (receive_message(client.nm_fd, &response) < 0) {
        printf("Error: Failed to receive response\n");
        return;
    }
    
    if (response.error_code == SUCCESS) {
        printf("%s", response.data);
    } else {
        printf("Error: %s\n", get_error_string(response.error_code));
    }
}

// CREATE command
void cmd_create(char* filename) {
    if (!filename) {
        printf("Usage: CREATE <filename>\n");
        return;
    }
    
    Message msg;
    init_message(&msg);
    msg.type = MSG_CREATE_FILE;
    strncpy(msg.username, client.username, MAX_USERNAME_LEN - 1);
    strncpy(msg.filename, filename, MAX_FILENAME_LEN - 1);
    
    send_message(client.nm_fd, &msg);
    
    Message response;
    if (receive_message(client.nm_fd, &response) < 0) {
        printf("Error: Failed to receive response\n");
        return;
    }
    
    if (response.error_code == SUCCESS) {
        printf("File Created Successfully!\n");
    } else {
        printf("Error: %s\n", get_error_string(response.error_code));
    }
}

// READ command
void cmd_read(char* filename) {
    if (!filename) {
        printf("Usage: READ <filename>\n");
        return;
    }
    
    // Request SS info from NM
    Message msg;
    init_message(&msg);
    msg.type = MSG_READ_FILE;
    strncpy(msg.username, client.username, MAX_USERNAME_LEN - 1);
    strncpy(msg.filename, filename, MAX_FILENAME_LEN - 1);
    
    send_message(client.nm_fd, &msg);
    
    Message ss_info;
    if (receive_message(client.nm_fd, &ss_info) < 0) {
        printf("Error: Failed to receive SS info\n");
        return;
    }
    
    if (ss_info.error_code != SUCCESS) {
        printf("Error: %s\n", get_error_string(ss_info.error_code));
        return;
    }
    
    // Connect to SS
    int ss_fd = connect_to_storage_server(ss_info.client_ip, ss_info.client_port);
    if (ss_fd < 0) {
        printf("Error: Failed to connect to Storage Server\n");
        return;
    }
    
    // Send read request to SS
    Message read_msg;
    init_message(&read_msg);
    read_msg.type = MSG_READ_FILE;
    strncpy(read_msg.filename, filename, MAX_FILENAME_LEN - 1);
    send_message(ss_fd, &read_msg);
    
    // Receive content
    Message content_msg;
    if (receive_message(ss_fd, &content_msg) < 0) {
        printf("Error: Failed to receive file content\n");
        close(ss_fd);
        return;
    }
    
    if (content_msg.error_code == SUCCESS) {
        printf("%s\n", content_msg.data);
    } else {
        printf("Error: %s\n", get_error_string(content_msg.error_code));
    }
    
    close(ss_fd);
}

// WRITE command
void cmd_write(char* filename, int sentence_num) {
    if (!filename) {
        printf("Usage: WRITE <filename> <sentence_number>\n");
        return;
    }
    
    // Request SS info from NM
    Message msg;
    init_message(&msg);
    msg.type = MSG_WRITE_FILE;
    strncpy(msg.username, client.username, MAX_USERNAME_LEN - 1);
    strncpy(msg.filename, filename, MAX_FILENAME_LEN - 1);
    msg.sentence_num = sentence_num;
    
    send_message(client.nm_fd, &msg);
    
    Message ss_info;
    if (receive_message(client.nm_fd, &ss_info) < 0) {
        printf("Error: Failed to receive SS info\n");
        return;
    }
    
    if (ss_info.error_code != SUCCESS) {
        printf("Error: %s\n", get_error_string(ss_info.error_code));
        return;
    }
    
    // Connect to SS
    int ss_fd = connect_to_storage_server(ss_info.client_ip, ss_info.client_port);
    if (ss_fd < 0) {
        printf("Error: Failed to connect to Storage Server\n");
        return;
    }
    
    // Send write request
    Message write_msg;
    init_message(&write_msg);
    write_msg.type = MSG_WRITE_FILE;
    strncpy(write_msg.filename, filename, MAX_FILENAME_LEN - 1);
    strncpy(write_msg.username, client.username, MAX_USERNAME_LEN - 1);
    write_msg.sentence_num = sentence_num;
    send_message(ss_fd, &write_msg);
    
    // Wait for lock acknowledgment
    Message ack;
    if (receive_message(ss_fd, &ack) < 0 || ack.error_code != SUCCESS) {
        printf("Error: %s\n", ack.error_code != SUCCESS ? 
               get_error_string(ack.error_code) : "Failed to lock sentence");
        close(ss_fd);
        return;
    }
    
    printf("Sentence locked. Enter updates (format: <word_index> <content>):\n");
    printf("Type ETIRW when done.\n");
    
    // Read updates from user
    char line[MAX_BUFFER_SIZE];
    while (1) {
        printf("> ");
        fflush(stdout);
        
        if (!fgets(line, sizeof(line), stdin)) break;
        
        // Remove newline
        char* newline = strchr(line, '\n');
        if (newline) *newline = '\0';
        
        if (strcmp(trim_whitespace(line), "ETIRW") == 0) {
            Message end_msg;
            init_message(&end_msg);
            strcpy(end_msg.data, "ETIRW");
            send_message(ss_fd, &end_msg);
            break;
        }
        
        // Parse word_index and content
        int word_idx;
        char content[MAX_CONTENT_LEN];
        if (sscanf(line, "%d %[^\n]", &word_idx, content) == 2) {
            Message update_msg;
            init_message(&update_msg);
            update_msg.word_index = word_idx;
            strncpy(update_msg.data, content, MAX_CONTENT_LEN - 1);
            send_message(ss_fd, &update_msg);
            
            // Wait for ACK after each word update
            Message ack;
            if (receive_message(ss_fd, &ack) < 0 || ack.error_code != SUCCESS) {
                printf("Error updating word: %s\n", ack.error_code != SUCCESS ? 
                       get_error_string(ack.error_code) : "Connection lost");
                close(ss_fd);
                return;
            }
        } else {
            printf("Invalid format. Use: <word_index> <content>\n");
        }
    }
    
    // Receive final response
    Message final_response;
    if (receive_message(ss_fd, &final_response) >= 0) {
        if (final_response.error_code == SUCCESS) {
            printf("Write Successful!\n");
        } else {
            printf("Error: %s\n", get_error_string(final_response.error_code));
        }
    }
    
    close(ss_fd);
}

// STREAM command
void cmd_stream(char* filename) {
    if (!filename) {
        printf("Usage: STREAM <filename>\n");
        return;
    }
    
    // Request SS info
    Message msg;
    init_message(&msg);
    msg.type = MSG_STREAM_FILE;
    strncpy(msg.username, client.username, MAX_USERNAME_LEN - 1);
    strncpy(msg.filename, filename, MAX_FILENAME_LEN - 1);
    
    send_message(client.nm_fd, &msg);
    
    Message ss_info;
    if (receive_message(client.nm_fd, &ss_info) < 0 || ss_info.error_code != SUCCESS) {
        printf("Error: %s\n", ss_info.error_code != SUCCESS ? 
               get_error_string(ss_info.error_code) : "Failed to get SS info");
        return;
    }
    
    // Connect to SS
    int ss_fd = connect_to_storage_server(ss_info.client_ip, ss_info.client_port);
    if (ss_fd < 0) {
        printf("Error: Failed to connect to Storage Server\n");
        return;
    }
    
    // Send stream request
    Message stream_msg;
    init_message(&stream_msg);
    stream_msg.type = MSG_STREAM_FILE;
    strncpy(stream_msg.filename, filename, MAX_FILENAME_LEN - 1);
    send_message(ss_fd, &stream_msg);
    
    // Receive and display words
    while (1) {
        Message word_msg;
        if (receive_message(ss_fd, &word_msg) < 0) {
            printf("\nError: Storage server disconnected\n");
            break;
        }
        
        if (word_msg.type == MSG_STOP) {
            printf("\n");
            break;
        }
        
        if (word_msg.error_code != SUCCESS) {
            printf("\nError: %s\n", get_error_string(word_msg.error_code));
            break;
        }
        
        printf("%s ", word_msg.data);
        fflush(stdout);
    }
    
    close(ss_fd);
}

// UNDO command
void cmd_undo(char* filename) {
    if (!filename) {
        printf("Usage: UNDO <filename>\n");
        return;
    }
    
    // Request SS info from Name Server
    Message msg;
    init_message(&msg);
    msg.type = MSG_UNDO_FILE;
    strncpy(msg.username, client.username, MAX_USERNAME_LEN - 1);
    strncpy(msg.filename, filename, MAX_FILENAME_LEN - 1);
    
    send_message(client.nm_fd, &msg);
    
    Message response;
    if (receive_message(client.nm_fd, &response) < 0) {
        printf("Error: Failed to receive response\n");
        return;
    }
    
    // Check if NS returned error or SS info
    if (response.type == MSG_RESPONSE && response.error_code != SUCCESS) {
        printf("Error: %s\n", get_error_string(response.error_code));
        return;
    }
    
    if (response.type != MSG_SS_INFO) {
        printf("Error: Unexpected response from server\n");
        return;
    }
    
    // Connect directly to Storage Server
    int ss_fd = connect_to_storage_server(response.client_ip, response.client_port);
    if (ss_fd < 0) {
        printf("Error: Could not connect to storage server\n");
        return;
    }
    
    // Send UNDO request to SS
    Message ss_msg;
    init_message(&ss_msg);
    ss_msg.type = MSG_UNDO_FILE;
    strncpy(ss_msg.username, client.username, MAX_USERNAME_LEN - 1);
    strncpy(ss_msg.filename, filename, MAX_FILENAME_LEN - 1);
    
    if (send_message(ss_fd, &ss_msg) < 0) {
        printf("Error: Failed to send UNDO request\n");
        close(ss_fd);
        return;
    }
    
    // Receive response from SS
    Message ss_response;
    if (receive_message(ss_fd, &ss_response) < 0) {
        printf("Error: Failed to receive response from storage server\n");
        close(ss_fd);
        return;
    }
    
    close(ss_fd);
    
    if (ss_response.error_code == SUCCESS) {
        printf("Undo Successful!\n");
    } else {
        printf("Error: %s\n", get_error_string(ss_response.error_code));
    }
}

// DELETE command
void cmd_delete(char* filename) {
    if (!filename) {
        printf("Usage: DELETE <filename>\n");
        return;
    }
    
    Message msg;
    init_message(&msg);
    msg.type = MSG_DELETE_FILE;
    strncpy(msg.username, client.username, MAX_USERNAME_LEN - 1);
    strncpy(msg.filename, filename, MAX_FILENAME_LEN - 1);
    
    send_message(client.nm_fd, &msg);
    
    Message response;
    if (receive_message(client.nm_fd, &response) < 0) {
        printf("Error: Failed to receive response\n");
        return;
    }
    
    if (response.error_code == SUCCESS) {
        printf("File '%s' deleted successfully!\n", filename);
    } else {
        printf("Error: %s\n", get_error_string(response.error_code));
    }
}

// INFO command
void cmd_info(char* filename) {
    if (!filename) {
        printf("Usage: INFO <filename>\n");
        return;
    }
    
    Message msg;
    init_message(&msg);
    msg.type = MSG_INFO_FILE;
    strncpy(msg.username, client.username, MAX_USERNAME_LEN - 1);
    strncpy(msg.filename, filename, MAX_FILENAME_LEN - 1);
    
    send_message(client.nm_fd, &msg);
    
    Message response;
    if (receive_message(client.nm_fd, &response) < 0) {
        printf("Error: Failed to receive response\n");
        return;
    }
    
    if (response.error_code == SUCCESS) {
        printf("%s", response.data);
    } else {
        printf("Error: %s\n", get_error_string(response.error_code));
    }
}

// LIST command
void cmd_list() {
    Message msg;
    init_message(&msg);
    msg.type = MSG_LIST_USERS;
    strncpy(msg.username, client.username, MAX_USERNAME_LEN - 1);
    
    send_message(client.nm_fd, &msg);
    
    Message response;
    if (receive_message(client.nm_fd, &response) < 0) {
        printf("Error: Failed to receive response\n");
        return;
    }
    
    if (response.error_code == SUCCESS) {
        printf("%s", response.data);
    } else {
        printf("Error: %s\n", get_error_string(response.error_code));
    }
}

// ADDACCESS command
void cmd_add_access(char* args) {
    if (!args) {
        printf("Usage: ADDACCESS -R|-W <filename> <username>\n");
        return;
    }
    
    char flag[4], filename[MAX_FILENAME_LEN], username[MAX_USERNAME_LEN];
    if (sscanf(args, "%s %s %s", flag, filename, username) != 3) {
        printf("Usage: ADDACCESS -R|-W <filename> <username>\n");
        return;
    }
    
    Message msg;
    init_message(&msg);
    msg.type = MSG_ADD_ACCESS;
    strncpy(msg.username, client.username, MAX_USERNAME_LEN - 1);
    strncpy(msg.filename, filename, MAX_FILENAME_LEN - 1);
    strncpy(msg.data, username, MAX_USERNAME_LEN - 1);
    
    if (strcmp(flag, "-R") == 0) {
        msg.flags = PERM_READ;
    } else if (strcmp(flag, "-W") == 0) {
        msg.flags = PERM_READWRITE;
    } else {
        printf("Invalid flag. Use -R for read or -W for write access\n");
        return;
    }
    
    send_message(client.nm_fd, &msg);
    
    Message response;
    if (receive_message(client.nm_fd, &response) < 0) {
        printf("Error: Failed to receive response\n");
        return;
    }
    
    if (response.error_code == SUCCESS) {
        printf("Access granted successfully!\n");
    } else {
        printf("Error: %s\n", get_error_string(response.error_code));
    }
}

// REMACCESS command
void cmd_rem_access(char* filename, char* username) {
    if (!filename || !username) {
        printf("Usage: REMACCESS <filename> <username>\n");
        return;
    }
    
    Message msg;
    init_message(&msg);
    msg.type = MSG_REM_ACCESS;
    strncpy(msg.username, client.username, MAX_USERNAME_LEN - 1);
    strncpy(msg.filename, filename, MAX_FILENAME_LEN - 1);
    strncpy(msg.data, username, MAX_USERNAME_LEN - 1);
    
    send_message(client.nm_fd, &msg);
    
    Message response;
    if (receive_message(client.nm_fd, &response) < 0) {
        printf("Error: Failed to receive response\n");
        return;
    }
    
    if (response.error_code == SUCCESS) {
        printf("Access removed successfully!\n");
    } else {
        printf("Error: %s\n", get_error_string(response.error_code));
    }
}

// EXEC command
void cmd_exec(char* filename) {
    if (!filename) {
        printf("Usage: EXEC <filename>\n");
        return;
    }
    
    // Request SS info from Name Server
    Message msg;
    init_message(&msg);
    msg.type = MSG_EXEC_FILE;
    strncpy(msg.username, client.username, MAX_USERNAME_LEN - 1);
    strncpy(msg.filename, filename, MAX_FILENAME_LEN - 1);
    
    send_message(client.nm_fd, &msg);
    
    Message response;
    if (receive_message(client.nm_fd, &response) < 0) {
        printf("Error: Failed to receive response\n");
        return;
    }
    
    if (response.error_code != SUCCESS) {
        printf("Error: %s\n", get_error_string(response.error_code));
        return;
    }
    
    // Connect directly to Storage Server
    char* ss_ip = response.data;
    int ss_port = response.data_len;
    
    int ss_fd = connect_to_storage_server(ss_ip, ss_port);
    if (ss_fd < 0) {
        printf("Error: Failed to connect to Storage Server\n");
        return;
    }
    
    // Request file content
    Message read_msg;
    init_message(&read_msg);
    read_msg.type = MSG_READ_FILE;
    strncpy(read_msg.filename, filename, MAX_FILENAME_LEN - 1);
    strncpy(read_msg.username, client.username, MAX_USERNAME_LEN - 1);
    
    if (send_message(ss_fd, &read_msg) < 0) {
        printf("Error: Failed to send read request\n");
        close(ss_fd);
        return;
    }
    
    Message content_response;
    if (receive_message(ss_fd, &content_response) < 0) {
        printf("Error: Failed to receive file content\n");
        close(ss_fd);
        return;
    }
    
    close(ss_fd);
    
    if (content_response.error_code != SUCCESS) {
        printf("Error: %s\n", get_error_string(content_response.error_code));
        return;
    }
    
    // Execute each line as a shell command
    char* content = content_response.data;
    char* saveptr = NULL;
    char* line = strtok_r(content, "\n", &saveptr);
    
    printf("\n=== Executing Commands ===\n");
    while (line) {
        // Trim whitespace
        while (*line == ' ' || *line == '\t') line++;
        if (*line == '\0') {
            line = strtok_r(NULL, "\n", &saveptr);
            continue;
        }
        
        printf("\n$ %s\n", line);
        FILE* pipe = popen(line, "r");
        if (pipe) {
            char buffer[256];
            while (fgets(buffer, sizeof(buffer), pipe) != NULL) {
                printf("%s", buffer);
            }
            pclose(pipe);
        } else {
            printf("[Command execution failed]\n");
        }
        
        line = strtok_r(NULL, "\n", &saveptr);
    }
    printf("\n=== Execution Complete ===\n\n");
}

// Print help
void print_help() {
    printf("\n=== Available Commands ===\n");
    printf("VIEW [-a] [-l] [-al]     - List files\n");
    printf("CREATE <filename>        - Create a new file\n");
    printf("READ <filename>          - Read file content\n");
    printf("WRITE <file> <sent_num>  - Write to file\n");
    printf("DELETE <filename>        - Delete a file\n");
    printf("INFO <filename>          - Get file information\n");
    printf("STREAM <filename>        - Stream file content\n");
    printf("UNDO <filename>          - Undo last change\n");
    printf("LIST                     - List all users\n");
    printf("ADDACCESS -R|-W <file> <user> - Grant access\n");
    printf("REMACCESS <file> <user>  - Remove access\n");
    printf("EXEC <filename>          - Execute file as commands\n");
    printf("HELP                     - Show this help\n");
    printf("EXIT                     - Exit client\n");
    printf("==========================\n\n");
}

// Handle command
void handle_command(char* command) {
    char* cmd = strtok(command, " \t\n");
    if (!cmd) return;
    
    // Convert to uppercase for comparison
    for (char* p = cmd; *p; p++) *p = toupper(*p);
    
    if (strcmp(cmd, "VIEW") == 0) {
        char* args = strtok(NULL, "\n");
        cmd_view(args);
    } else if (strcmp(cmd, "CREATE") == 0) {
        char* filename = strtok(NULL, " \t\n");
        cmd_create(filename);
    } else if (strcmp(cmd, "READ") == 0) {
        char* filename = strtok(NULL, " \t\n");
        cmd_read(filename);
    } else if (strcmp(cmd, "WRITE") == 0) {
        char* filename = strtok(NULL, " \t\n");
        char* sent_str = strtok(NULL, " \t\n");
        if (filename && sent_str) {
            cmd_write(filename, atoi(sent_str));
        } else {
            printf("Usage: WRITE <filename> <sentence_number>\n");
        }
    } else if (strcmp(cmd, "DELETE") == 0) {
        char* filename = strtok(NULL, " \t\n");
        cmd_delete(filename);
    } else if (strcmp(cmd, "INFO") == 0) {
        char* filename = strtok(NULL, " \t\n");
        cmd_info(filename);
    } else if (strcmp(cmd, "STREAM") == 0) {
        char* filename = strtok(NULL, " \t\n");
        cmd_stream(filename);
    } else if (strcmp(cmd, "UNDO") == 0) {
        char* filename = strtok(NULL, " \t\n");
        cmd_undo(filename);
    } else if (strcmp(cmd, "LIST") == 0) {
        cmd_list();
    } else if (strcmp(cmd, "ADDACCESS") == 0) {
        char* args = strtok(NULL, "\n");
        cmd_add_access(args);
    } else if (strcmp(cmd, "REMACCESS") == 0) {
        char* filename = strtok(NULL, " \t\n");
        char* username = strtok(NULL, " \t\n");
        cmd_rem_access(filename, username);
    } else if (strcmp(cmd, "EXEC") == 0) {
        char* filename = strtok(NULL, " \t\n");
        cmd_exec(filename);
    } else if (strcmp(cmd, "HELP") == 0) {
        print_help();
    } else if (strcmp(cmd, "EXIT") == 0) {
        client.running = 0;
    } else {
        printf("Unknown command: %s\n", cmd);
        printf("Type HELP for available commands\n");
    }
}

// Signal handler
void signal_handler(int signum) {
    if (signum == SIGINT || signum == SIGTERM) {
        printf("\n\nShutting down client...\n");
        client.running = 0;
    }
}

// Main function
int main(int argc, char* argv[]) {
    if (argc != 3) {
        fprintf(stderr, "Usage: %s <name_server_ip> <name_server_port>\n", argv[0]);
        return 1;
    }
    
    char* nm_ip = argv[1];
    int nm_port = atoi(argv[2]);
    
    // Setup signal handler
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);
    
    // Initialize client
    init_client(nm_ip, nm_port);
    
    // Connect to Name Server
    if (connect_to_name_server() < 0) {
        fprintf(stderr, "Failed to connect to Name Server\n");
        return 1;
    }
    
    printf("\n===========================================\n");
    printf("   Connected to LangOS File System\n");
    printf("   User: %s\n", client.username);
    printf("===========================================\n");
    print_help();
    
    // Command loop
    char command[MAX_BUFFER_SIZE];
    while (client.running) {
        printf("%s> ", client.username);
        fflush(stdout);
        
        if (!fgets(command, sizeof(command), stdin)) {
            break;
        }
        
        if (strlen(command) > 1) {
            handle_command(command);
        }
    }
    
    // Cleanup
    close(client.nm_fd);
    printf("\nDisconnected from LangOS File System\n");
    return 0;
}

