#ifndef COMMON_H
#define COMMON_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <time.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <dirent.h>
#include <signal.h>
#include <stdarg.h>

// Configuration
#define MAX_FILENAME_LEN 256
#define MAX_USERNAME_LEN 64
#define MAX_PATH_LEN 512
#define MAX_CONTENT_LEN 65536
#define MAX_BUFFER_SIZE 8192
#define MAX_CLIENTS 100
#define MAX_STORAGE_SERVERS 50
#define MAX_FILES_PER_SS 1000
#define MAX_SENTENCE_LEN 2048
#define MAX_WORD_LEN 128
#define STREAM_DELAY_US 100000  // 0.1 seconds in microseconds

// Error Codes
#define SUCCESS 0
#define ERR_FILE_NOT_FOUND 1
#define ERR_NO_READ_ACCESS 2
#define ERR_NO_WRITE_ACCESS 3
#define ERR_FILE_EXISTS 4
#define ERR_INVALID_INDEX 5
#define ERR_SENTENCE_LOCKED 6
#define ERR_NOT_OWNER 7
#define ERR_SS_UNAVAILABLE 8
#define ERR_INVALID_COMMAND 9
#define ERR_NETWORK_ERROR 10
#define ERR_PERMISSION_DENIED 11
#define ERR_USER_NOT_FOUND 12
#define ERR_INVALID_OPERATION 13
#define ERR_TIMEOUT 14
#define ERR_ALREADY_LOCKED 15

// Access Permissions
#define PERM_NONE 0
#define PERM_READ 1
#define PERM_WRITE 2
#define PERM_READWRITE 3

// Message Types
#define MSG_CLIENT_REGISTER 100
#define MSG_SS_REGISTER 101
#define MSG_CREATE_FILE 102
#define MSG_DELETE_FILE 103
#define MSG_READ_FILE 104
#define MSG_WRITE_FILE 105
#define MSG_VIEW_FILES 106
#define MSG_INFO_FILE 107
#define MSG_LIST_USERS 108
#define MSG_ADD_ACCESS 109
#define MSG_REM_ACCESS 110
#define MSG_EXEC_FILE 111
#define MSG_STREAM_FILE 112
#define MSG_UNDO_FILE 113
#define MSG_UPDATE_METADATA 114
#define MSG_GET_FILE_STATS 115
#define MSG_RESPONSE 200
#define MSG_ERROR 201
#define MSG_ACK 202
#define MSG_STOP 203
#define MSG_SS_INFO 204
#define MSG_FILE_CONTENT 205

// Utility Macros
#define LOG_INFO(fmt, ...) log_message("INFO", __FILE__, __LINE__, fmt, ##__VA_ARGS__)
#define LOG_ERROR(fmt, ...) log_message("ERROR", __FILE__, __LINE__, fmt, ##__VA_ARGS__)
// #define LOG_DEBUG(fmt, ...) log_message("DEBUG", __FILE__, __LINE__, fmt, ##__VA_ARGS__)
#define LOG_DEBUG(fmt, ...) // Debug logging disabled

// Global error code to string mapping
const char* get_error_string(int error_code);

// Logging function
void log_message(const char* level, const char* file, int line, const char* format, ...);

// Utility functions
char* trim_whitespace(char* str);
int is_sentence_delimiter(char c);
long get_timestamp();
char* get_timestamp_string();
void ensure_directory(const char* path);

#endif // COMMON_H
