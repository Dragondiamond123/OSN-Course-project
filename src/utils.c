#include "../include/common.h"
#include <stdarg.h>
#include <time.h>
//---------------------------------------------------------llm code starts here ---------------------------------------------------------
// Error code to string mapping
const char* get_error_string(int error_code) {
    switch(error_code) {
        case SUCCESS: return "Success";
        case ERR_FILE_NOT_FOUND: return "File not found";
        case ERR_NO_READ_ACCESS: return "No read access";
        case ERR_NO_WRITE_ACCESS: return "No write access";
        case ERR_FILE_EXISTS: return "File already exists";
        case ERR_INVALID_INDEX: return "Invalid index";
        case ERR_SENTENCE_LOCKED: return "Sentence is locked by another user";
        case ERR_NOT_OWNER: return "Not the file owner";
        case ERR_SS_UNAVAILABLE: return "Storage server unavailable";
        case ERR_INVALID_COMMAND: return "Invalid command";
        case ERR_NETWORK_ERROR: return "Network error";
        case ERR_PERMISSION_DENIED: return "Permission denied";
        case ERR_USER_NOT_FOUND: return "User not found";
        case ERR_INVALID_OPERATION: return "Invalid operation";
        case ERR_TIMEOUT: return "Operation timeout";
        case ERR_ALREADY_LOCKED: return "Resource already locked";
        default: return "Unknown error";
    }
}

// Logging function with timestamp
void log_message(const char* level, const char* file, int line, const char* format, ...) {
    time_t now = time(NULL);
    struct tm* tm_info = localtime(&now);
    char timestamp[26];
    strftime(timestamp, 26, "%Y-%m-%d %H:%M:%S", tm_info);
    
    fprintf(stderr, "[%s] [%s] %s:%d - ", timestamp, level, file, line);
    
    va_list args;
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
    
    fprintf(stderr, "\n");
    fflush(stderr);
}

// Trim leading and trailing whitespace
char* trim_whitespace(char* str) {
    char* end;
    
    // Trim leading space
    while(*str == ' ' || *str == '\t' || *str == '\n' || *str == '\r') str++;
    
    if(*str == 0) return str;
    
    // Trim trailing space
    end = str + strlen(str) - 1;
    while(end > str && (*end == ' ' || *end == '\t' || *end == '\n' || *end == '\r')) end--;
    
    *(end + 1) = '\0';
    return str;
}

void ensure_directory(const char* path) {
    struct stat st;
    if (stat(path, &st) == -1) {
        mkdir(path, 0777);
    }
}

// Check if character is a sentence delimiter
int is_sentence_delimiter(char c) {
    return (c == '.' || c == '!' || c == '?');
}

// Get current timestamp in milliseconds
long get_timestamp() {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    return ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

// Get timestamp as formatted string
char* get_timestamp_string() {
    static char buffer[26];
    time_t now = time(NULL);
    struct tm* tm_info = localtime(&now);
    strftime(buffer, 26, "%Y-%m-%d %H:%M:%S", tm_info);
    return buffer;
}
//---------------------------------------------------------llm code ends here -----------------------------------------------------------