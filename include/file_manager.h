#ifndef FILE_MANAGER_H
#define FILE_MANAGER_H

#include "common.h"
#include "protocol.h"

// Sentence lock structure
typedef struct SentenceLock {
    int sentence_num;
    char locked_by[MAX_USERNAME_LEN];
    pthread_mutex_t mutex;
    int is_locked;
    struct SentenceLock* next;
} SentenceLock;

// File structure with undo support
typedef struct FileEntry {
    char filename[MAX_FILENAME_LEN];
    char* content;
    char* previous_content;  // For undo
    int sentence_count;
    SentenceLock* locks;
    pthread_rwlock_t rwlock;
    struct FileEntry* next;
} FileEntry;

// File Manager
typedef struct {
    FileEntry* files;
    pthread_mutex_t lock;
    char storage_path[MAX_PATH_LEN];
} FileManager;

// File operations
FileManager* create_file_manager(const char* storage_path);
int file_create(FileManager* fm, const char* filename, const char* owner);
int file_delete(FileManager* fm, const char* filename);
char* file_read(FileManager* fm, const char* filename);
int file_write(FileManager* fm, const char* filename, int sentence_num, 
               int word_index, const char* content, const char* username);
// Commit entire content atomically; when set_undo!=0, snapshot previous_content before commit
int file_commit(FileManager* fm, const char* filename, const char* new_content, int set_undo);
int file_undo(FileManager* fm, const char* filename);
int file_lock_sentence(FileManager* fm, const char* filename, int sentence_num, const char* username);
int file_unlock_sentence(FileManager* fm, const char* filename, int sentence_num, const char* username);
int file_get_info(FileManager* fm, const char* filename, long* size, int* word_count, int* char_count);
void file_manager_destroy(FileManager* fm);

// Sentence parsing utilities
int parse_sentences(const char* content, char*** sentences);
int parse_words(const char* sentence, char*** words);
char* apply_word_update(const char* sentence, int word_index, const char* new_content);
void free_sentences(char** sentences, int count);
void free_words(char** words, int count);

#endif // FILE_MANAGER_H
