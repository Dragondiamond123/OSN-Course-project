#include "../include/common.h"
#include "../include/protocol.h"
#include "../include/trie.h"
#include "../include/cache.h"
#include <signal.h>
#include <stdarg.h>
//---------------------------------------------------------llm code starts here ---------------------------------------------------------
// Name Server State
typedef struct RegisteredUser {
    char username[MAX_USERNAME_LEN];
    struct RegisteredUser* next;
} RegisteredUser;

typedef struct {
    int server_fd;
    int port;
    Trie* file_index;
    LRUCache* cache;
    StorageServerInfo* storage_servers;
    ClientInfo* clients;
    FileMetadata* metadata_list;
    RegisteredUser* registered_users;
    pthread_mutex_t ss_lock;
    pthread_mutex_t client_lock;
    pthread_mutex_t metadata_lock;
    pthread_mutex_t registry_lock;
    int running;
    int next_ss_id;
} NameServer;

NameServer ns;

// Function declarations
void* handle_client(void* arg);
void* handle_storage_server(void* arg);
void handle_client_request(int client_fd, Message* msg);
void handle_ss_registration(int ss_fd, Message* msg);
FileMetadata* create_file_metadata(const char* filename, const char* owner, int ss_id);
FileMetadata* get_file_metadata(const char* filename);
int check_access(const char* filename, const char* username, int required_perm);
void add_access_to_file(const char* filename, const char* username, int perm);
void remove_access_from_file(const char* filename, const char* username);
StorageServerInfo* get_storage_server(int ss_id);
void log_to_file(const char* format, ...);

// Persistence helpers
// Use ensure_directory from utils.c (common.h)

static int user_in_registry(const char* username) {
    RegisteredUser* u = ns.registered_users;
    while (u) {
        if (strcmp(u->username, username) == 0) return 1;
        u = u->next;
    }
    return 0;
}

static void add_user_registry_if_new(const char* username) {
    pthread_mutex_lock(&ns.registry_lock);
    if (!user_in_registry(username)) {
        // Add to in-memory list
        RegisteredUser* u = (RegisteredUser*)malloc(sizeof(RegisteredUser));
        strncpy(u->username, username, MAX_USERNAME_LEN - 1);
        u->username[MAX_USERNAME_LEN - 1] = '\0';
        u->next = ns.registered_users;
        ns.registered_users = u;
        // Append to disk
        FILE* uf = fopen("metadata/users.db", "a");
        if (uf) { fprintf(uf, "%s\n", username); fclose(uf); }
    }
    pthread_mutex_unlock(&ns.registry_lock);
}

static void load_user_registry() {
    ensure_directory("metadata");
    FILE* uf = fopen("metadata/users.db", "r");
    if (!uf) return;
    char line[256];
    while (fgets(line, sizeof(line), uf)) {
        trim_whitespace(line);
        if (line[0] == '\0') continue;
        if (!user_in_registry(line)) {
            RegisteredUser* u = (RegisteredUser*)malloc(sizeof(RegisteredUser));
            strncpy(u->username, line, MAX_USERNAME_LEN - 1);
            u->username[MAX_USERNAME_LEN - 1] = '\0';
            u->next = ns.registered_users;
            ns.registered_users = u;
        }
    }
    fclose(uf);
}

static void save_metadata_to_disk() {
    ensure_directory("metadata");
    FILE* mf = fopen("metadata/files.db", "w");
    if (!mf) return;
    pthread_mutex_lock(&ns.metadata_lock);
    FileMetadata* m = ns.metadata_list;
    while (m) {
        // Build ACL string: username:perm,username:perm
        char acl[1024]; acl[0] = '\0';
        AccessControl* a = m->acl; int first = 1;
        while (a) {
            char entry[160];
            int perm = a->permissions; // 1,2,3
            snprintf(entry, sizeof(entry), "%s:%d", a->username, perm);
            if (!first) strncat(acl, ",", sizeof(acl) - strlen(acl) - 1);
            strncat(acl, entry, sizeof(acl) - strlen(acl) - 1);
            first = 0;
            a = a->next;
        }
        fprintf(mf, "%s|%s|%ld|%ld|%ld|%s|%ld|%d|%d|%d|%s\n",
            m->filename, m->owner, (long)m->created, (long)m->last_modified,
            (long)m->last_accessed, m->last_accessed_by, m->size, m->word_count,
            m->char_count, m->ss_id, acl);
        m = m->next;
    }
    pthread_mutex_unlock(&ns.metadata_lock);
    fclose(mf);
}

static void load_metadata_from_disk() {
    ensure_directory("metadata");
    FILE* mf = fopen("metadata/files.db", "r");
    if (!mf) return;
    char line[4096];
    while (fgets(line, sizeof(line), mf)) {
        trim_whitespace(line);
        if (!line[0]) continue;
        // Tokenize by '|'
        char* save = NULL;
        char* filename = strtok_r(line, "|", &save);
        char* owner = strtok_r(NULL, "|", &save);
        char* created = strtok_r(NULL, "|", &save);
        char* lastmod = strtok_r(NULL, "|", &save);
        char* lastacc = strtok_r(NULL, "|", &save);
        char* lastacc_by = strtok_r(NULL, "|", &save);
        char* size = strtok_r(NULL, "|", &save);
        char* wcount = strtok_r(NULL, "|", &save);
        char* ccount = strtok_r(NULL, "|", &save);
        char* ssid = strtok_r(NULL, "|", &save);
        char* acl = strtok_r(NULL, "|", &save);
        if (!filename || !owner || !created || !lastmod || !lastacc || !lastacc_by || !size || !wcount || !ccount || !ssid) continue;
        FileMetadata* m = (FileMetadata*)malloc(sizeof(FileMetadata));
        memset(m, 0, sizeof(FileMetadata));
        strncpy(m->filename, filename, MAX_FILENAME_LEN - 1);
        strncpy(m->owner, owner, MAX_USERNAME_LEN - 1);
        m->created = (time_t)atol(created);
        m->last_modified = (time_t)atol(lastmod);
        m->last_accessed = (time_t)atol(lastacc);
        strncpy(m->last_accessed_by, lastacc_by, MAX_USERNAME_LEN - 1);
        m->size = atol(size);
        m->word_count = atoi(wcount);
        m->char_count = atoi(ccount);
        m->ss_id = atoi(ssid);
        m->acl = NULL;
        m->next = ns.metadata_list;
        ns.metadata_list = m;
        // Parse ACLs
        if (acl && acl[0]) {
            char* save2 = NULL; char* pair = strtok_r(acl, ",", &save2);
            while (pair) {
                char* sep = strchr(pair, ':');
                if (sep) {
                    *sep = '\0';
                    const char* user = pair; int perm = atoi(sep + 1);
                    AccessControl* a = (AccessControl*)malloc(sizeof(AccessControl));
                    strncpy(a->username, user, MAX_USERNAME_LEN - 1);
                    a->username[MAX_USERNAME_LEN - 1] = '\0';
                    a->permissions = perm;
                    a->next = m->acl; m->acl = a;
                }
                pair = strtok_r(NULL, ",", &save2);
            }
        } else {
            // Ensure owner has at least RW
            AccessControl* owner_acl = (AccessControl*)malloc(sizeof(AccessControl));
            strncpy(owner_acl->username, m->owner, MAX_USERNAME_LEN - 1);
            owner_acl->username[MAX_USERNAME_LEN - 1] = '\0';
            owner_acl->permissions = PERM_READWRITE;
            owner_acl->next = NULL;
            m->acl = owner_acl;
        }
        // Insert into trie
        trie_insert(ns.file_index, m->filename, m);
    }
    fclose(mf);
}

// Initialize name server
void init_name_server(int port) {
    memset(&ns, 0, sizeof(NameServer));
    ns.port = port;
    ns.file_index = create_trie();
    ns.cache = create_cache();
    ns.storage_servers = NULL;
    ns.clients = NULL;
    ns.metadata_list = NULL;
    ns.registered_users = NULL;
    pthread_mutex_init(&ns.ss_lock, NULL);
    pthread_mutex_init(&ns.client_lock, NULL);
    pthread_mutex_init(&ns.metadata_lock, NULL);
    pthread_mutex_init(&ns.registry_lock, NULL);
    ns.running = 1;
    ns.next_ss_id = 1;
    // Ensure directories exist
    ensure_directory("logs");
    ensure_directory("metadata");
    // Load persisted state
    load_user_registry();
    load_metadata_from_disk();

    LOG_INFO("Name Server initialized on port %d", port);
}

// Create server socket
int create_server_socket(int port) {
    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd < 0) {
        LOG_ERROR("Socket creation failed: %s", strerror(errno));
        return -1;
    }
    
    int opt = 1;
    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        LOG_ERROR("Setsockopt failed: %s", strerror(errno));
        close(server_fd);
        return -1;
    }
    
    struct sockaddr_in address;
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;
    address.sin_port = htons(port);
    
    if (bind(server_fd, (struct sockaddr*)&address, sizeof(address)) < 0) {
        LOG_ERROR("Bind failed: %s", strerror(errno));
        close(server_fd);
        return -1;
    }
    
    if (listen(server_fd, MAX_CLIENTS) < 0) {
        LOG_ERROR("Listen failed: %s", strerror(errno));
        close(server_fd);
        return -1;
    }
    
    LOG_INFO("Server socket created and listening on port %d", port);
    return server_fd;
}

// Log to file
void log_to_file(const char* format, ...) {
    FILE* log_file = fopen("logs/name_server.log", "a");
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

// Create file metadata
FileMetadata* create_file_metadata(const char* filename, const char* owner, int ss_id) {
    FileMetadata* metadata = (FileMetadata*)malloc(sizeof(FileMetadata));
    strncpy(metadata->filename, filename, MAX_FILENAME_LEN - 1);
    metadata->filename[MAX_FILENAME_LEN - 1] = '\0';
    strncpy(metadata->owner, owner, MAX_USERNAME_LEN - 1);
    metadata->owner[MAX_USERNAME_LEN - 1] = '\0';
    metadata->created = time(NULL);
    metadata->last_modified = time(NULL);
    metadata->last_accessed = time(NULL);
    strncpy(metadata->last_accessed_by, owner, MAX_USERNAME_LEN - 1);
    metadata->size = 0;
    metadata->word_count = 0;
    metadata->char_count = 0;
    metadata->ss_id = ss_id;
    metadata->acl = NULL;
    metadata->next = NULL;
    
    // Owner has full access
    AccessControl* owner_acl = (AccessControl*)malloc(sizeof(AccessControl));
    strncpy(owner_acl->username, owner, MAX_USERNAME_LEN - 1);
    owner_acl->permissions = PERM_READWRITE;
    owner_acl->next = NULL;
    metadata->acl = owner_acl;
    
    return metadata;
}

// Get file metadata
FileMetadata* get_file_metadata(const char* filename) {
    // Check cache first
    FileMetadata* cached = cache_get(ns.cache, filename);
    if (cached) return cached;
    
    // Search in trie
    FileMetadata* metadata = trie_search(ns.file_index, filename);
    if (metadata) {
        cache_put(ns.cache, filename, metadata);
    }
    
    return metadata;
}

// Check access permissions
int check_access(const char* filename, const char* username, int required_perm) {
    FileMetadata* metadata = get_file_metadata(filename);
    if (!metadata) return 0;
    
    AccessControl* acl = metadata->acl;
    while (acl) {
        if (strcmp(acl->username, username) == 0) {
            if (required_perm == PERM_READ) {
                return (acl->permissions & PERM_READ) != 0;
            } else if (required_perm == PERM_WRITE) {
                return (acl->permissions & PERM_WRITE) != 0;
            }
        }
        acl = acl->next;
    }
    
    return 0;
}

// Add access to file
void add_access_to_file(const char* filename, const char* username, int perm) {
    pthread_mutex_lock(&ns.metadata_lock);
    
    FileMetadata* metadata = get_file_metadata(filename);
    if (!metadata) {
        pthread_mutex_unlock(&ns.metadata_lock);
        return;
    }
    
    // Check if user already has access
    AccessControl* acl = metadata->acl;
    while (acl) {
        if (strcmp(acl->username, username) == 0) {
            acl->permissions = perm;
            pthread_mutex_unlock(&ns.metadata_lock);
            return;
        }
        acl = acl->next;
    }
    
    // Add new ACL entry
    AccessControl* new_acl = (AccessControl*)malloc(sizeof(AccessControl));
    strncpy(new_acl->username, username, MAX_USERNAME_LEN - 1);
    new_acl->permissions = perm;
    new_acl->next = metadata->acl;
    metadata->acl = new_acl;
    
    pthread_mutex_unlock(&ns.metadata_lock);
}

// Remove access from file
void remove_access_from_file(const char* filename, const char* username) {
    pthread_mutex_lock(&ns.metadata_lock);
    
    FileMetadata* metadata = get_file_metadata(filename);
    if (!metadata) {
        pthread_mutex_unlock(&ns.metadata_lock);
        return;
    }
    
    AccessControl* prev = NULL;
    AccessControl* acl = metadata->acl;
    
    while (acl) {
        if (strcmp(acl->username, username) == 0) {
            if (prev) {
                prev->next = acl->next;
            } else {
                metadata->acl = acl->next;
            }
            free(acl);
            pthread_mutex_unlock(&ns.metadata_lock);
            return;
        }
        prev = acl;
        acl = acl->next;
    }
    
    pthread_mutex_unlock(&ns.metadata_lock);
}

// Get storage server by ID
StorageServerInfo* get_storage_server(int ss_id) {
    pthread_mutex_lock(&ns.ss_lock);
    
    StorageServerInfo* ss = ns.storage_servers;
    while (ss) {
        if (ss->id == ss_id && ss->is_active) {
            pthread_mutex_unlock(&ns.ss_lock);
            return ss;
        }
        ss = ss->next;
    }
    
    pthread_mutex_unlock(&ns.ss_lock);
    return NULL;
}

// Handle storage server registration
void handle_ss_registration(int ss_fd, Message* msg) {
    LOG_INFO("Storage server registration request from %s:%d", msg->client_ip, msg->client_port);
    log_to_file("SS_REGISTER from %s:%d", msg->client_ip, msg->client_port);
    
    pthread_mutex_lock(&ns.ss_lock);
    
    // Create new storage server info
    StorageServerInfo* ss = (StorageServerInfo*)malloc(sizeof(StorageServerInfo));
    ss->id = ns.next_ss_id++;
    strncpy(ss->ip, msg->client_ip, INET_ADDRSTRLEN - 1);
    ss->nm_port = msg->client_port;
    ss->client_port = msg->ss_port;
    ss->socket_fd = ss_fd;
    ss->is_active = 1;
    ss->file_count = 0;
    ss->file_list = NULL;
    ss->last_heartbeat = time(NULL);
    pthread_mutex_init(&ss->lock, NULL);
    ss->next = ns.storage_servers;
    ns.storage_servers = ss;
    
    // Parse file list from msg->data (newline-separated)
    if (msg->data_len > 0 && msg->data[0] != '\0') {
        char* list = strdup(msg->data);
        int count = 0;
        for (char* p = list; *p; ++p) if (*p == '\n') count++;
        ss->file_list = (char**)calloc(count + 1, sizeof(char*));
        char* saveptr = NULL;
        char* tok = strtok_r(list, "\n", &saveptr);
        int idx = 0;
        while (tok) {
            ss->file_list[idx++] = strdup(tok);
            tok = strtok_r(NULL, "\n", &saveptr);
        }
        ss->file_count = idx;
        free(list);
    }

    pthread_mutex_unlock(&ns.ss_lock);
    
    // Update metadata for all files from this storage server
    if (ss->file_count > 0) {
        pthread_mutex_lock(&ns.metadata_lock);
        for (int i = 0; i < ss->file_count; i++) {
            FileMetadata* meta = get_file_metadata(ss->file_list[i]);
            if (meta) {
                meta->ss_id = ss->id;
            }
        }
        pthread_mutex_unlock(&ns.metadata_lock);
    }
    
    // Send acknowledgment with assigned ID
    Message response;
    init_message(&response);
    response.type = MSG_ACK;
    response.error_code = SUCCESS;
    response.flags = ss->id;
    send_message(ss_fd, &response);
    
    LOG_INFO("Storage server registered with ID %d", ss->id);
    printf("[NM] Storage Server %d registered (%s:%d)\n", ss->id, ss->ip, ss->client_port);
    if (ss->file_count > 0) {
        printf("[NM] SS%d initial files: %d\n", ss->id, ss->file_count);
    }
}

// Handle client registration
void handle_client_registration(int client_fd, Message* msg) {
    LOG_INFO("Client registration: user=%s, ip=%s:%d", 
             msg->username, msg->client_ip, msg->client_port);
    log_to_file("CLIENT_REGISTER user=%s from %s:%d", 
                msg->username, msg->client_ip, msg->client_port);
    
    pthread_mutex_lock(&ns.client_lock);
    
    ClientInfo* client = (ClientInfo*)malloc(sizeof(ClientInfo));
    strncpy(client->username, msg->username, MAX_USERNAME_LEN - 1);
    strncpy(client->ip, msg->client_ip, INET_ADDRSTRLEN - 1);
    client->nm_port = msg->client_port;
    client->ss_port = msg->ss_port;
    client->socket_fd = client_fd;
    client->connected_at = time(NULL);
    client->next = ns.clients;
    ns.clients = client;
    
    pthread_mutex_unlock(&ns.client_lock);
    
    Message response;
    init_message(&response);
    response.type = MSG_ACK;
    response.error_code = SUCCESS;
    send_message(client_fd, &response);
    
    LOG_INFO("Client registered: %s", msg->username);
    printf("[NM] Client '%s' connected\n", msg->username);

    // Persist user registry (deduplicated)
    add_user_registry_if_new(msg->username);
}

// Handle CREATE file request
void handle_create_file(int client_fd, Message* msg) {
    LOG_INFO("CREATE request from %s@%s:%d for file=%s", msg->username, msg->client_ip, msg->client_port, msg->filename);
    log_to_file("CREATE request: file=%s user=%s from %s:%d", msg->filename, msg->username, msg->client_ip, msg->client_port);
    
    Message response;
    init_message(&response);
    response.type = MSG_RESPONSE;
    
    // Check if file exists
    if (get_file_metadata(msg->filename)) {
        response.error_code = ERR_FILE_EXISTS;
        snprintf(response.data, MAX_CONTENT_LEN, "File '%s' already exists", msg->filename);
        send_message(client_fd, &response);
        printf("[NM] CREATE failed: File exists - %s\n", msg->filename);
        return;
    }
    
    // Select storage server (round-robin)
    pthread_mutex_lock(&ns.ss_lock);
    StorageServerInfo* ss = ns.storage_servers;
    if (!ss || !ss->is_active) {
        pthread_mutex_unlock(&ns.ss_lock);
        response.error_code = ERR_SS_UNAVAILABLE;
        snprintf(response.data, MAX_CONTENT_LEN, "No storage server available");
        send_message(client_fd, &response);
        printf("[NM] CREATE failed: No storage server\n");
        return;
    }
    pthread_mutex_unlock(&ns.ss_lock);
    
    // Forward to storage server (fire and forget - SS will create the physical file)
    Message ss_msg;
    copy_message(&ss_msg, msg);
    ss_msg.type = MSG_CREATE_FILE;
    send_message(ss->socket_fd, &ss_msg);  // Send but don't wait for response
    
    // Create metadata immediately (assume SS will succeed)
    LOG_DEBUG("Creating metadata for file: %s", msg->filename);
    pthread_mutex_lock(&ns.metadata_lock);
    LOG_DEBUG("Acquired metadata_lock");
    FileMetadata* metadata = create_file_metadata(msg->filename, msg->username, ss->id);
    metadata->next = ns.metadata_list;
    ns.metadata_list = metadata;
    
    // Insert into trie
    trie_insert(ns.file_index, msg->filename, metadata);
    
    pthread_mutex_unlock(&ns.metadata_lock);
    
    // Persist metadata
    save_metadata_to_disk();
    
    LOG_INFO("File created successfully: %s by %s, assigned to SS%d@%s:%d", 
             msg->filename, msg->username, ss->id, ss->ip, ss->client_port);
    response.error_code = SUCCESS;
    snprintf(response.data, MAX_CONTENT_LEN, "File created: %s", msg->filename);
    
    send_message(client_fd, &response);
    LOG_INFO("Sent SUCCESS response to %s@%s:%d for CREATE %s", 
             msg->username, msg->client_ip, msg->client_port, msg->filename);
}

// Handle VIEW files request
void handle_view_files(int client_fd, Message* msg) {
    LOG_INFO("VIEW request: user=%s, flags=%d", msg->username, msg->flags);
    log_to_file("VIEW user=%s flags=%d", msg->username, msg->flags);
    
    int show_all = msg->flags & 0x01;  // -a flag
    int show_details = msg->flags & 0x02;  // -l flag
    
    Message response;
    init_message(&response);
    response.type = MSG_RESPONSE;
    response.error_code = SUCCESS;
    
    char buffer[MAX_CONTENT_LEN] = "";
    
    if (show_details) {
        strcat(buffer, "-------------------------------------------------------------------------------\n");
        strcat(buffer, "|        Filename        |   Words  |   Chars  |   Last Access Time   |  Owner  |\n");
        strcat(buffer, "|------------------------|----------|----------|-----------------------|---------|\n");
    }
    
    pthread_mutex_lock(&ns.metadata_lock);
    FileMetadata* metadata = ns.metadata_list;
    while (metadata) {
        int has_access = check_access(metadata->filename, msg->username, PERM_READ);
        
        if (show_all || has_access) {
            if (show_details) {
                char time_str[20];
                struct tm* tm_info = localtime(&metadata->last_accessed);
                strftime(time_str, 20, "%Y-%m-%d %H:%M", tm_info);

                char line[512];
                snprintf(line, sizeof(line), "| %-22.22s | %8d | %8ld | %21s | %-7.7s |\n",
                        metadata->filename, metadata->word_count, (long)metadata->char_count,
                        time_str, metadata->owner);
                strcat(buffer, line);
            } else {
                strcat(buffer, "--> ");
                strcat(buffer, metadata->filename);
                strcat(buffer, "\n");
            }
        }
        metadata = metadata->next;
    }
    pthread_mutex_unlock(&ns.metadata_lock);
    
    if (show_details) {
        strcat(buffer, "-------------------------------------------------------------------------------\n");
    }
    
    strncpy(response.data, buffer, MAX_CONTENT_LEN - 1);
    send_message(client_fd, &response);
    printf("[NM] VIEW request served to %s\n", msg->username);
}

// Handle READ file request - return SS info
void handle_read_file(int client_fd, Message* msg) {
    LOG_INFO("READ request from %s@%s:%d for file=%s", msg->username, msg->client_ip, msg->client_port, msg->filename);
    log_to_file("READ request: file=%s user=%s from %s:%d", msg->filename, msg->username, msg->client_ip, msg->client_port);
    
    Message response;
    init_message(&response);
    response.type = MSG_SS_INFO;
    
    // Check file exists
    FileMetadata* metadata = get_file_metadata(msg->filename);
    if (!metadata) {
        response.error_code = ERR_FILE_NOT_FOUND;
        snprintf(response.data, MAX_CONTENT_LEN, "File '%s' not found", msg->filename);
        send_message(client_fd, &response);
        printf("[NM] READ failed: File not found - %s\n", msg->filename);
        return;
    }
    
    // Check access
    if (!check_access(msg->filename, msg->username, PERM_READ)) {
        response.error_code = ERR_NO_READ_ACCESS;
        snprintf(response.data, MAX_CONTENT_LEN, "No read access to '%s'", msg->filename);
        send_message(client_fd, &response);
        printf("[NM] READ denied: No access for %s to %s\n", msg->username, msg->filename);
        return;
    }
    
    // Get storage server
    StorageServerInfo* ss = get_storage_server(metadata->ss_id);
    if (!ss) {
        response.error_code = ERR_SS_UNAVAILABLE;
        snprintf(response.data, MAX_CONTENT_LEN, "Storage server unavailable");
        send_message(client_fd, &response);
        printf("[NM] READ failed: SS unavailable\n");
        return;
    }
    
    // Return SS info to client
    response.error_code = SUCCESS;
    strncpy(response.client_ip, ss->ip, INET_ADDRSTRLEN - 1);
    response.client_port = ss->client_port;
    send_message(client_fd, &response);
    
    LOG_INFO("Directed %s@%s:%d to SS%d@%s:%d for READ %s", 
             msg->username, msg->client_ip, msg->client_port, ss->id, ss->ip, ss->client_port, msg->filename);
    
    // Update metadata
    metadata->last_accessed = time(NULL);
    strncpy(metadata->last_accessed_by, msg->username, MAX_USERNAME_LEN - 1);
    
    printf("[NM] READ: Directed %s to SS%d for file %s\n", 
           msg->username, ss->id, msg->filename);
}

// Handle WRITE file request - return SS info (requires WRITE access)
void handle_write_file(int client_fd, Message* msg) {
    LOG_INFO("WRITE request from %s@%s:%d for file=%s, sentence=%d", 
             msg->username, msg->client_ip, msg->client_port, msg->filename, msg->sentence_num);
    log_to_file("WRITE request: file=%s sentence=%d user=%s from %s:%d", 
                msg->filename, msg->sentence_num, msg->username, msg->client_ip, msg->client_port);

    Message response;
    init_message(&response);
    response.type = MSG_SS_INFO;

    FileMetadata* metadata = get_file_metadata(msg->filename);
    if (!metadata) {
        response.error_code = ERR_FILE_NOT_FOUND;
        snprintf(response.data, MAX_CONTENT_LEN, "File '%s' not found", msg->filename);
        send_message(client_fd, &response);
        return;
    }

    if (!check_access(msg->filename, msg->username, PERM_WRITE)) {
        response.error_code = ERR_NO_WRITE_ACCESS;
        snprintf(response.data, MAX_CONTENT_LEN, "No write access to '%s'", msg->filename);
        send_message(client_fd, &response);
        return;
    }

    StorageServerInfo* ss = get_storage_server(metadata->ss_id);
    if (!ss) {
        response.error_code = ERR_SS_UNAVAILABLE;
        snprintf(response.data, MAX_CONTENT_LEN, "Storage server unavailable");
        send_message(client_fd, &response);
        return;
    }

    response.error_code = SUCCESS;
    strncpy(response.client_ip, ss->ip, INET_ADDRSTRLEN - 1);
    response.client_port = ss->client_port;
    send_message(client_fd, &response);
    
    LOG_INFO("Directed %s@%s:%d to SS%d@%s:%d for WRITE %s (sentence %d)", 
             msg->username, msg->client_ip, msg->client_port, ss->id, ss->ip, ss->client_port, 
             msg->filename, msg->sentence_num);
}

// Handle DELETE file request
void handle_delete_file(int client_fd, Message* msg) {
    LOG_INFO("DELETE request: file=%s, user=%s", msg->filename, msg->username);
    log_to_file("DELETE file=%s user=%s", msg->filename, msg->username);

    Message response;
    init_message(&response);
    response.type = MSG_RESPONSE;

    FileMetadata* metadata = get_file_metadata(msg->filename);
    if (!metadata) {
        response.error_code = ERR_FILE_NOT_FOUND;
        snprintf(response.data, MAX_CONTENT_LEN, "File '%s' not found", msg->filename);
        send_message(client_fd, &response);
        return;
    }

    // Only owner can delete
    if (strcmp(metadata->owner, msg->username) != 0) {
        response.error_code = ERR_NOT_OWNER;
        snprintf(response.data, MAX_CONTENT_LEN, "Only owner can delete file");
        send_message(client_fd, &response);
        return;
    }

    StorageServerInfo* ss = get_storage_server(metadata->ss_id);
    if (!ss) {
        response.error_code = ERR_SS_UNAVAILABLE;
        snprintf(response.data, MAX_CONTENT_LEN, "Storage server unavailable");
        send_message(client_fd, &response);
        return;
    }

    // Forward delete to SS (fire and forget - SS will delete the physical file)
    Message fwd;
    copy_message(&fwd, msg);
    fwd.type = MSG_DELETE_FILE;
    send_message(ss->socket_fd, &fwd);  // Send but don't wait for response
    
    // Remove metadata and trie entry immediately
    pthread_mutex_lock(&ns.metadata_lock);
    
    // Remove from linked list
    FileMetadata* prev = NULL; FileMetadata* cur = ns.metadata_list;
    while (cur) {
        if (cur == metadata) {
            if (prev) prev->next = cur->next; else ns.metadata_list = cur->next;
            break;
        }
        prev = cur; cur = cur->next;
    }
    
    // Remove from cache
    cache_remove(ns.cache, msg->filename);
    
    // Remove from trie
    trie_delete(ns.file_index, msg->filename);
    
    // Free the metadata structure (free ACL first)
    while (metadata->acl) {
        AccessControl* temp = metadata->acl;
        metadata->acl = metadata->acl->next;
        free(temp);
    }
    free(metadata);
    
    pthread_mutex_unlock(&ns.metadata_lock);

    // Persist metadata after deletion
    save_metadata_to_disk();

    response.error_code = SUCCESS;
    snprintf(response.data, MAX_CONTENT_LEN, "File '%s' deleted successfully!", msg->filename);
    send_message(client_fd, &response);
}

// Helper: Count words in a buffer
static int count_words(const char* s) {
    int in_word = 0, count = 0;
    for (const char* p = s; *p; ++p) {
        if (*p == ' ' || *p == '\n' || *p == '\t' || *p == '\r') {
            if (in_word) in_word = 0;
        } else {
            if (!in_word) { in_word = 1; count++; }
        }
    }
    return count;
}

// Handle INFO request
void handle_info_file(int client_fd, Message* msg) {
    LOG_INFO("INFO request: file=%s, user=%s", msg->filename, msg->username);
    log_to_file("INFO file=%s user=%s", msg->filename, msg->username);

    Message response; init_message(&response); response.type = MSG_RESPONSE;

    FileMetadata* metadata = get_file_metadata(msg->filename);
    if (!metadata) {
        response.error_code = ERR_FILE_NOT_FOUND;
        snprintf(response.data, MAX_CONTENT_LEN, "File '%s' not found", msg->filename);
        send_message(client_fd, &response);
        LOG_DEBUG("INFO failed: File not found - %s", msg->filename);
        return;
    }

    // Use cached metadata (don't query SS to avoid blocking)
    long size = metadata->size;
    int word_count = metadata->word_count;
    int char_count = metadata->char_count;
    
    // Update last accessed info
    metadata->last_accessed = time(NULL);
    strncpy(metadata->last_accessed_by, msg->username, MAX_USERNAME_LEN - 1);

    char created[20], modified[20], accessed[20];
    struct tm* tm_info;
    tm_info = localtime(&metadata->created); strftime(created, 20, "%Y-%m-%d %H:%M", tm_info);
    tm_info = localtime(&metadata->last_modified); strftime(modified, 20, "%Y-%m-%d %H:%M", tm_info);
    tm_info = localtime(&metadata->last_accessed); strftime(accessed, 20, "%Y-%m-%d %H:%M", tm_info);

    char acl_buf[512] = "";
    AccessControl* acl = metadata->acl; int first = 1;
    while (acl) {
        char entry[128];
        snprintf(entry, sizeof(entry), "%s (%s)", acl->username, (acl->permissions==PERM_READWRITE?"RW":(acl->permissions==PERM_WRITE?"W":"R")));
        if (!first) {
            strcat(acl_buf, ", ");
        }
        first = 0;
        strncat(acl_buf, entry, sizeof(acl_buf) - strlen(acl_buf) - 1);
        acl = acl->next;
    }

    snprintf(response.data, MAX_CONTENT_LEN,
        "--> File: %s\n--> Owner: %s\n--> Created: %s\n--> Last Modified: %s\n--> Size: %ld bytes\n--> Words: %d\n--> Chars: %d\n--> Access: %s\n--> Last Accessed: %s by %s\n",
        metadata->filename, metadata->owner, created, modified, size, word_count, char_count, acl_buf, accessed, metadata->last_accessed_by);

    response.error_code = SUCCESS;
    LOG_DEBUG("INFO response sent for %s", msg->filename);
    send_message(client_fd, &response);
}

// Handle LIST users
void handle_list_users(int client_fd, Message* msg) {
    (void)msg;
    Message response; init_message(&response); response.type = MSG_RESPONSE; response.error_code = SUCCESS;
    char buf[MAX_CONTENT_LEN] = "";
    // Prefer showing all registered users
    pthread_mutex_lock(&ns.registry_lock);
    RegisteredUser* u = ns.registered_users;
    while (u) {
        strcat(buf, "--> "); strcat(buf, u->username); strcat(buf, "\n");
        u = u->next;
    }
    pthread_mutex_unlock(&ns.registry_lock);
    if (buf[0] == '\0') {
        // Fallback to currently connected if registry empty
        pthread_mutex_lock(&ns.client_lock);
        ClientInfo* c = ns.clients;
        while (c) { strcat(buf, "--> "); strcat(buf, c->username); strcat(buf, "\n"); c = c->next; }
        pthread_mutex_unlock(&ns.client_lock);
    }
    strncpy(response.data, buf, MAX_CONTENT_LEN-1);
    send_message(client_fd, &response);
}

// Handle ADDACCESS
void handle_add_access(int client_fd, Message* msg) {
    Message response; init_message(&response); response.type = MSG_RESPONSE;
    FileMetadata* metadata = get_file_metadata(msg->filename);
    if (!metadata) { response.error_code = ERR_FILE_NOT_FOUND; send_message(client_fd, &response); return; }
    if (strcmp(metadata->owner, msg->username) != 0) { response.error_code = ERR_NOT_OWNER; send_message(client_fd, &response); return; }
    add_access_to_file(msg->filename, msg->data, msg->flags);
    // Persist metadata
    save_metadata_to_disk();
    response.error_code = SUCCESS; snprintf(response.data, MAX_CONTENT_LEN, "Access granted successfully!");
    send_message(client_fd, &response);
}

// Handle REMACCESS
void handle_rem_access(int client_fd, Message* msg) {
    Message response; init_message(&response); response.type = MSG_RESPONSE;
    FileMetadata* metadata = get_file_metadata(msg->filename);
    if (!metadata) { response.error_code = ERR_FILE_NOT_FOUND; send_message(client_fd, &response); return; }
    if (strcmp(metadata->owner, msg->username) != 0) { response.error_code = ERR_NOT_OWNER; send_message(client_fd, &response); return; }
    remove_access_from_file(msg->filename, msg->data);
    // Persist metadata
    save_metadata_to_disk();
    response.error_code = SUCCESS; snprintf(response.data, MAX_CONTENT_LEN, "Access removed successfully!");
    send_message(client_fd, &response);
}

// Handle UNDO (return SS info to client for direct connection)
void handle_undo_file(int client_fd, Message* msg) {
    LOG_INFO("UNDO request: file=%s, user=%s", msg->filename, msg->username);
    
    Message response;
    init_message(&response);
    response.type = MSG_SS_INFO;
    
    FileMetadata* metadata = get_file_metadata(msg->filename);
    if (!metadata) {
        response.error_code = ERR_FILE_NOT_FOUND;
        snprintf(response.data, MAX_CONTENT_LEN, "File '%s' not found", msg->filename);
        send_message(client_fd, &response);
        return;
    }
    
    // Check if user is owner or has write access
    if (!check_access(msg->filename, msg->username, PERM_WRITE)) {
        response.error_code = ERR_NO_WRITE_ACCESS;
        snprintf(response.data, MAX_CONTENT_LEN, "No write access to '%s'", msg->filename);
        send_message(client_fd, &response);
        return;
    }
    
    StorageServerInfo* ss = get_storage_server(metadata->ss_id);
    if (!ss) {
        response.error_code = ERR_SS_UNAVAILABLE;
        snprintf(response.data, MAX_CONTENT_LEN, "Storage server unavailable");
        send_message(client_fd, &response);
        return;
    }
    
    // Return SS info to client for direct connection
    response.error_code = SUCCESS;
    strncpy(response.client_ip, ss->ip, INET_ADDRSTRLEN - 1);
    response.client_port = ss->client_port;
    send_message(client_fd, &response);
    
    LOG_INFO("UNDO route provided: %s:%d", ss->ip, ss->client_port);
}

// Handle EXEC - return SS info for direct connection
void handle_exec_file(int client_fd, Message* msg) {
    Message response;
    init_message(&response);
    response.type = MSG_SS_INFO;
    
    FileMetadata* metadata = get_file_metadata(msg->filename);
    if (!metadata) {
        response.error_code = ERR_FILE_NOT_FOUND;
        send_message(client_fd, &response);
        return;
    }
    
    if (!check_access(msg->filename, msg->username, PERM_READ)) {
        response.error_code = ERR_NO_READ_ACCESS;
        send_message(client_fd, &response);
        return;
    }
    
    StorageServerInfo* ss = get_storage_server(metadata->ss_id);
    if (!ss || !ss->is_active) {
        response.error_code = ERR_SS_UNAVAILABLE;
        send_message(client_fd, &response);
        return;
    }
    
    // Send SS routing information to client for direct connection
    response.error_code = SUCCESS;
    strncpy(response.data, ss->ip, sizeof(response.data) - 1);
    response.data_len = ss->client_port;
    send_message(client_fd, &response);
    
    LOG_INFO("EXEC route provided: %s:%d for file %s", ss->ip, ss->client_port, msg->filename);
}

// Handle client request router
void handle_client_request(int client_fd, Message* msg) {
    switch (msg->type) {
        case MSG_CLIENT_REGISTER:
            handle_client_registration(client_fd, msg);
            break;
        case MSG_CREATE_FILE:
            handle_create_file(client_fd, msg);
            break;
        case MSG_VIEW_FILES:
            handle_view_files(client_fd, msg);
            break;
        case MSG_READ_FILE:
            handle_read_file(client_fd, msg);  // Same logic for both
            break;
        case MSG_STREAM_FILE:
            handle_read_file(client_fd, msg);
            break;
        case MSG_WRITE_FILE:
            handle_write_file(client_fd, msg);
            break;
        case MSG_DELETE_FILE:
            handle_delete_file(client_fd, msg);
            break;
        case MSG_UNDO_FILE:
            handle_undo_file(client_fd, msg);
            break;
        case MSG_INFO_FILE:
            handle_info_file(client_fd, msg);
            break;
        case MSG_LIST_USERS:
            handle_list_users(client_fd, msg);
            break;
        case MSG_ADD_ACCESS:
            handle_add_access(client_fd, msg);
            break;
        case MSG_REM_ACCESS:
            handle_rem_access(client_fd, msg);
            break;
        case MSG_EXEC_FILE:
            handle_exec_file(client_fd, msg);
            break;
        default:
            LOG_ERROR("Unknown message type: %d", msg->type);
            break;
    }
}

// Thread to handle a client connection
void* handle_client(void* arg) {
    int client_fd = *(int*)arg;
    free(arg);

    Message msg;
    // Read first message to determine connection type
    if (receive_message(client_fd, &msg) < 0) {
        LOG_INFO("Connection closed before first message");
        close(client_fd);
        return NULL;
    }

    if (msg.type == MSG_SS_REGISTER) {
        // Treat this socket as Storage Server control connection
        handle_ss_registration(client_fd, &msg);
        LOG_INFO("Storage server registered, listening for messages");
        
        // Keep thread alive and listen for SS messages (metadata updates, etc.)
        while (ns.running) {
            if (receive_message(client_fd, &msg) < 0) {
                LOG_INFO("Storage server disconnected");
                break;
            }
            
            LOG_INFO("Received message from SS, type=%d", msg.type);
            
            // Handle SS messages
            if (msg.type == MSG_UPDATE_METADATA) {
                LOG_INFO("Received metadata update from SS for file=%s (size=%d, words=%d, chars=%d, user=%s)",
                         msg.filename, msg.data_len, msg.word_index, msg.sentence_num, msg.username);
                
                pthread_mutex_lock(&ns.metadata_lock);
                FileMetadata* metadata = get_file_metadata(msg.filename);
                if (metadata) {
                    metadata->size = msg.data_len;
                    metadata->word_count = msg.word_index;
                    metadata->char_count = msg.sentence_num;
                    metadata->last_modified = time(NULL);
                    strncpy(metadata->last_accessed_by, msg.username, MAX_USERNAME_LEN - 1);
                    metadata->last_accessed = time(NULL);
                    
                    LOG_INFO("Updated metadata for %s: size=%ld bytes, words=%d, chars=%d, last_modified_by=%s",
                             msg.filename, metadata->size, metadata->word_count, metadata->char_count, msg.username);
                    
                    pthread_mutex_unlock(&ns.metadata_lock);
                    // Persist metadata
                    save_metadata_to_disk();
                } else {
                    pthread_mutex_unlock(&ns.metadata_lock);
                    LOG_ERROR("Metadata update failed: file %s not found", msg.filename);
                }
            }
        }
    } else {
        // It's a client; process first message then loop
        handle_client_request(client_fd, &msg);
        while (ns.running) {
            if (receive_message(client_fd, &msg) < 0) {
                LOG_INFO("Client disconnected");
                break;
            }
            handle_client_request(client_fd, &msg);
        }
    }

    close(client_fd);
    return NULL;
}

// Thread to handle storage server connection
void* handle_storage_server(void* arg) {
    int ss_fd = *(int*)arg;
    free(arg);
    
    Message msg;
    
    // First message should be registration
    if (receive_message(ss_fd, &msg) < 0) {
        LOG_ERROR("Failed to receive SS registration");
        close(ss_fd);
        return NULL;
    }
    
    if (msg.type == MSG_SS_REGISTER) {
        handle_ss_registration(ss_fd, &msg);
    }
    
    // Keep connection alive for commands
    while (ns.running) {
        if (receive_message(ss_fd, &msg) < 0) {
            LOG_INFO("Storage server disconnected");
            break;
        }
        
        LOG_INFO("Received message from SS, type=%d", msg.type);
        
        // Handle SS messages (heartbeat, status updates, etc.)
        if (msg.type == MSG_UPDATE_METADATA) {
            LOG_INFO("Handling metadata update message for file: %s", msg.filename);
            // Update file metadata
            LOG_DEBUG("Received metadata update: file=%s, size=%d, words=%d, chars=%d",
                     msg.filename, msg.data_len, msg.word_index, msg.sentence_num);
            
            pthread_mutex_lock(&ns.metadata_lock);
            FileMetadata* metadata = get_file_metadata(msg.filename);
            if (metadata) {
                metadata->size = msg.data_len;
                metadata->word_count = msg.word_index;
                metadata->char_count = msg.sentence_num;
                metadata->last_modified = time(NULL);
                strncpy(metadata->last_accessed_by, msg.username, MAX_USERNAME_LEN - 1);
                metadata->last_accessed = time(NULL);
                LOG_DEBUG("Updated metadata for %s: size=%ld, words=%d, chars=%d",
                         msg.filename, metadata->size, metadata->word_count, metadata->char_count);
                
                // Persist metadata
                pthread_mutex_unlock(&ns.metadata_lock);
                save_metadata_to_disk();
            } else {
                pthread_mutex_unlock(&ns.metadata_lock);
                LOG_ERROR("Metadata update failed: file %s not found", msg.filename);
            }
        }
    }
    
    close(ss_fd);
    return NULL;
}

// Signal handler for graceful shutdown
void signal_handler(int signum) {
    if (signum == SIGINT || signum == SIGTERM) {
        LOG_INFO("Shutting down Name Server...");
        ns.running = 0;
        // Force exit after brief cleanup
        exit(0);
    }
}

// Main function
int main(int argc, char* argv[]) {
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <port>\n", argv[0]);
        return 1;
    }
    
    int port = atoi(argv[1]);
    if (port <= 0 || port > 65535) {
        fprintf(stderr, "Invalid port number\n");
        return 1;
    }
    
    // Setup signal handler
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);
    
    // Initialize name server
    init_name_server(port);
    
    // Create server socket
    int server_fd = create_server_socket(port);
    if (server_fd < 0) {
        LOG_ERROR("Failed to create server socket");
        return 1;
    }
    
    printf("===========================================\n");
    printf("   Name Server Started on Port %d\n", port);
    printf("===========================================\n");
    
    // Accept connections
    while (ns.running) {
        struct sockaddr_in client_addr;
        socklen_t addr_len = sizeof(client_addr);
        
        int* client_fd = malloc(sizeof(int));
        *client_fd = accept(server_fd, (struct sockaddr*)&client_addr, &addr_len);
        
        if (*client_fd < 0) {
            if (ns.running) {
                LOG_ERROR("Accept failed: %s", strerror(errno));
            }
            free(client_fd);
            continue;
        }
        
        char client_ip[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &client_addr.sin_addr, client_ip, INET_ADDRSTRLEN);
        LOG_INFO("New connection from %s:%d", client_ip, ntohs(client_addr.sin_port));
        
        // Create thread to handle connection
        pthread_t thread;
        pthread_create(&thread, NULL, handle_client, client_fd);
        pthread_detach(thread);
    }
    
    // Persist metadata one last time
    save_metadata_to_disk();

    // Cleanup
    close(server_fd);
    trie_destroy(ns.file_index);
    cache_destroy(ns.cache);
    pthread_mutex_destroy(&ns.ss_lock);
    pthread_mutex_destroy(&ns.client_lock);
    pthread_mutex_destroy(&ns.metadata_lock);
    pthread_mutex_destroy(&ns.registry_lock);
    
    printf("\n[NM] Name Server shut down gracefully\n");
    return 0;
}


//---------------------------------------------------------llm code ends here -----------------------------------------------------------