#include "../include/file_manager.h"
#include "../include/common.h"
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
//---------------------------------------------------------llm code starts here ---------------------------------------------------------
// Create file manager
FileManager* create_file_manager(const char* storage_path) {
    FileManager* fm = (FileManager*)malloc(sizeof(FileManager));
    if (fm) {
        fm->files = NULL;
        pthread_mutex_init(&fm->lock, NULL);
        strncpy(fm->storage_path, storage_path, MAX_PATH_LEN - 1);
        fm->storage_path[MAX_PATH_LEN - 1] = '\0';
        
        // Create storage directory if it doesn't exist
        mkdir(storage_path, 0755);
        LOG_INFO("File manager initialized with storage path: %s", storage_path);
    }
    return fm;
}

// Find file entry
static FileEntry* find_file(FileManager* fm, const char* filename) {
    FileEntry* current = fm->files;
    while (current) {
        if (strcmp(current->filename, filename) == 0) {
            return current;
        }
        current = current->next;
    }
    return NULL;
}

// Get file path
static void get_file_path(FileManager* fm, const char* filename, char* path) {
    // Ensure we don't overflow path buffer
    snprintf(path, MAX_PATH_LEN - 1, "%s/%s", fm->storage_path, filename);
    path[MAX_PATH_LEN - 1] = '\0';
}

// Parse content into sentences
int parse_sentences(const char* content, char*** sentences) {
    if (!content || !sentences) return 0;
    
    int capacity = 10;
    int count = 0;
    *sentences = (char**)malloc(capacity * sizeof(char*));
    
    char buffer[MAX_SENTENCE_LEN];
    int buf_idx = 0;
    
    for (int i = 0; content[i] != '\0'; i++) {
        buffer[buf_idx++] = content[i];
        
        if (is_sentence_delimiter(content[i])) {
            buffer[buf_idx] = '\0';
            
            if (count >= capacity) {
                capacity *= 2;
                *sentences = (char**)realloc(*sentences, capacity * sizeof(char*));
            }
            
            (*sentences)[count++] = strdup(buffer);
            buf_idx = 0;
            
            // Skip whitespace after delimiter
            while (content[i + 1] == ' ' || content[i + 1] == '\t' || content[i + 1] == '\n') {
                i++;
            }
        }
    }
    
    // Handle remaining content without delimiter
    if (buf_idx > 0) {
        buffer[buf_idx] = '\0';
        if (count >= capacity) {
            *sentences = (char**)realloc(*sentences, (capacity + 1) * sizeof(char*));
        }
        (*sentences)[count++] = strdup(buffer);
    }
    
    return count;
}

// Parse sentence into words
int parse_words(const char* sentence, char*** words) {
    if (!sentence || !words) return 0;
    
    int capacity = 10;
    int count = 0;
    *words = (char**)malloc(capacity * sizeof(char*));
    
    char buffer[MAX_WORD_LEN];
    int buf_idx = 0;
    
    for (int i = 0; sentence[i] != '\0'; i++) {
        if (sentence[i] == ' ' || sentence[i] == '\t' || sentence[i] == '\n') {
            if (buf_idx > 0) {
                buffer[buf_idx] = '\0';
                
                if (count >= capacity) {
                    capacity *= 2;
                    *words = (char**)realloc(*words, capacity * sizeof(char*));
                }
                
                (*words)[count++] = strdup(buffer);
                buf_idx = 0;
            }
        } else {
            buffer[buf_idx++] = sentence[i];
        }
    }
    
    if (buf_idx > 0) {
        buffer[buf_idx] = '\0';
        if (count >= capacity) {
            *words = (char**)realloc(*words, (capacity + 1) * sizeof(char*));
        }
        (*words)[count++] = strdup(buffer);
    }
    
    return count;
}

// Apply word update to sentence
char* apply_word_update(const char* sentence, int word_index, const char* new_content) {
    char** words;
    int word_count = parse_words(sentence, &words);
    
    LOG_DEBUG("apply_word_update: sentence='%s', word_index=%d, word_count=%d, new_content='%s'", 
              sentence ? sentence : "(null)", word_index, word_count, new_content);
    
    // Extract sentence delimiter from last word if present
    char sentence_delim = '\0';
    if (word_count > 0) {
        char* last_word = words[word_count - 1];
        int len = strlen(last_word);
        if (len > 0 && is_sentence_delimiter(last_word[len - 1])) {
            sentence_delim = last_word[len - 1];
            last_word[len - 1] = '\0';  // Remove delimiter temporarily
        }
    }
    
    // word_index is 1-based and represents the position/gap where to insert
    // Position 1 = before first word, Position 2 = after first word, etc.
    // word_index can be 1..word_count+1 (word_count+1 means append at end)
    if (word_index < 1 || word_index > word_count + 1) {
        LOG_ERROR("Invalid word_index: %d (word_count=%d, valid range: 1-%d)", 
                  word_index, word_count, word_count + 1);
        free_words(words, word_count);
        return NULL;
    }
    
    // Build result: insert at position word_index
    // Position N means insert at the Nth gap: 1=before all, 2=after word1, 3=after word2, etc.
    char* result = (char*)malloc(MAX_SENTENCE_LEN);
    result[0] = '\0';
    
    int words_added = 0;
    
    // Add words before insertion point
    for (int i = 0; i < word_index - 1 && i < word_count; i++) {
        if (words_added > 0) strcat(result, " ");
        strcat(result, words[i]);
        words_added++;
    }
    
    // Insert new content
    if (words_added > 0 && strlen(new_content) > 0) strcat(result, " ");
    strcat(result, new_content);
    words_added++;
    
    // Add remaining words after insertion point
    for (int i = word_index - 1; i < word_count; i++) {
        if (strlen(words[i]) > 0) {  // Skip if word is now empty (delimiter was removed)
            strcat(result, " ");
            strcat(result, words[i]);
            words_added++;
        }
    }
    
    // Add sentence delimiter back at the end if there was one
    if (sentence_delim != '\0') {
        int len = strlen(result);
        result[len] = sentence_delim;
        result[len + 1] = '\0';
    }
    
    LOG_DEBUG("apply_word_update result: '%s'", result);
    free_words(words, word_count);
    return result;
}

// Free sentence array
void free_sentences(char** sentences, int count) {
    for (int i = 0; i < count; i++) {
        free(sentences[i]);
    }
    free(sentences);
}

// Free word array
void free_words(char** words, int count) {
    for (int i = 0; i < count; i++) {
        free(words[i]);
    }
    free(words);
}

// Create file
int file_create(FileManager* fm, const char* filename, const char* owner) {
    if (!fm || !filename) return ERR_INVALID_OPERATION;
    
    pthread_mutex_lock(&fm->lock);
    
    // Check if file already exists
    if (find_file(fm, filename)) {
        pthread_mutex_unlock(&fm->lock);
        return ERR_FILE_EXISTS;
    }
    
    // Create file entry
    FileEntry* entry = (FileEntry*)malloc(sizeof(FileEntry));
    strncpy(entry->filename, filename, MAX_FILENAME_LEN - 1);
    entry->filename[MAX_FILENAME_LEN - 1] = '\0';
    entry->content = strdup("");
    entry->previous_content = NULL;
    entry->sentence_count = 0;
    entry->locks = NULL;
    pthread_rwlock_init(&entry->rwlock, NULL);
    entry->next = fm->files;
    fm->files = entry;
    
    // Write to disk
    char path[MAX_PATH_LEN];
    get_file_path(fm, filename, path);
    FILE* fp = fopen(path, "w");
    if (fp) {
        fclose(fp);
    }
    
    pthread_mutex_unlock(&fm->lock);
    LOG_INFO("Created file: %s by %s", filename, owner);
    return SUCCESS;
}

// Delete file
int file_delete(FileManager* fm, const char* filename) {
    if (!fm || !filename) return ERR_INVALID_OPERATION;
    
    pthread_mutex_lock(&fm->lock);
    
    FileEntry* prev = NULL;
    FileEntry* current = fm->files;
    
    while (current) {
        if (strcmp(current->filename, filename) == 0) {
            if (prev) {
                prev->next = current->next;
            } else {
                fm->files = current->next;
            }
            
            // Delete from disk
            char path[MAX_PATH_LEN];
            get_file_path(fm, filename, path);
            unlink(path);
            
            // Free memory
            free(current->content);
            if (current->previous_content) free(current->previous_content);
            pthread_rwlock_destroy(&current->rwlock);
            
            // Free locks
            SentenceLock* lock = current->locks;
            while (lock) {
                SentenceLock* next = lock->next;
                pthread_mutex_destroy(&lock->mutex);
                free(lock);
                lock = next;
            }
            
            free(current);
            pthread_mutex_unlock(&fm->lock);
            LOG_INFO("Deleted file: %s", filename);
            return SUCCESS;
        }
        prev = current;
        current = current->next;
    }
    
    pthread_mutex_unlock(&fm->lock);
    return ERR_FILE_NOT_FOUND;
}

// Read file
char* file_read(FileManager* fm, const char* filename) {
    if (!fm || !filename) return NULL;
    
    pthread_mutex_lock(&fm->lock);
    
    // Always check if file exists on disk first
    char path[MAX_PATH_LEN];
    get_file_path(fm, filename, path);
    
    FILE* fp = fopen(path, "r");
    if (!fp) {
        // File doesn't exist on disk
        pthread_mutex_unlock(&fm->lock);
        return NULL;
    }
    
    // File exists on disk, read it
    fseek(fp, 0, SEEK_END);
    long size = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    
    char* content = (char*)malloc(size + 1);
    fread(content, 1, size, fp);
    content[size] = '\0';
    fclose(fp);
    
    // Update memory cache if entry exists
    FileEntry* entry = find_file(fm, filename);
    if (entry) {
        pthread_rwlock_wrlock(&entry->rwlock);
        free(entry->content);
        entry->content = strdup(content);
        pthread_rwlock_unlock(&entry->rwlock);
    }
    
    pthread_mutex_unlock(&fm->lock);
    return content;
}

// Lock sentence for writing
int file_lock_sentence(FileManager* fm, const char* filename, int sentence_num, const char* username) {
    if (!fm || !filename || !username) return ERR_INVALID_OPERATION;
    
    pthread_mutex_lock(&fm->lock);
    
    FileEntry* entry = find_file(fm, filename);
    if (!entry) {
        pthread_mutex_unlock(&fm->lock);
        return ERR_FILE_NOT_FOUND;
    }
    
    // Find or create sentence lock
    SentenceLock* lock = entry->locks;
    while (lock) {
        if (lock->sentence_num == sentence_num) {
            if (lock->is_locked) {
                pthread_mutex_unlock(&fm->lock);
                return ERR_ALREADY_LOCKED;
            }
            pthread_mutex_lock(&lock->mutex);
            lock->is_locked = 1;
            strncpy(lock->locked_by, username, MAX_USERNAME_LEN - 1);
            pthread_mutex_unlock(&fm->lock);
            return SUCCESS;
        }
        lock = lock->next;
    }
    
    // Create new lock
    SentenceLock* new_lock = (SentenceLock*)malloc(sizeof(SentenceLock));
    new_lock->sentence_num = sentence_num;
    pthread_mutex_init(&new_lock->mutex, NULL);
    pthread_mutex_lock(&new_lock->mutex);
    new_lock->is_locked = 1;
    strncpy(new_lock->locked_by, username, MAX_USERNAME_LEN - 1);
    new_lock->next = entry->locks;
    entry->locks = new_lock;
    
    pthread_mutex_unlock(&fm->lock);
    return SUCCESS;
}

// Unlock sentence
int file_unlock_sentence(FileManager* fm, const char* filename, int sentence_num, const char* username) {
    if (!fm || !filename || !username) return ERR_INVALID_OPERATION;
    
    pthread_mutex_lock(&fm->lock);
    
    FileEntry* entry = find_file(fm, filename);
    if (!entry) {
        pthread_mutex_unlock(&fm->lock);
        return ERR_FILE_NOT_FOUND;
    }
    
    SentenceLock* lock = entry->locks;
    while (lock) {
        if (lock->sentence_num == sentence_num) {
            if (strcmp(lock->locked_by, username) != 0) {
                pthread_mutex_unlock(&fm->lock);
                return ERR_PERMISSION_DENIED;
            }
            lock->is_locked = 0;
            pthread_mutex_unlock(&lock->mutex);
            pthread_mutex_unlock(&fm->lock);
            return SUCCESS;
        }
        lock = lock->next;
    }
    
    pthread_mutex_unlock(&fm->lock);
    return ERR_INVALID_INDEX;
}

// Write to file
int file_write(FileManager* fm, const char* filename, int sentence_num, 
               int word_index, const char* content, const char* username) {
    if (!fm || !filename || !content || !username) return ERR_INVALID_OPERATION;
    
    pthread_mutex_lock(&fm->lock);
    
    FileEntry* entry = find_file(fm, filename);
    if (!entry) {
        pthread_mutex_unlock(&fm->lock);
        return ERR_FILE_NOT_FOUND;
    }
    
    pthread_rwlock_wrlock(&entry->rwlock);
    
    // Save for undo
    if (entry->previous_content) free(entry->previous_content);
    entry->previous_content = strdup(entry->content);
    
    // Parse sentences
    char** sentences;
    int sentence_count = parse_sentences(entry->content, &sentences);
    
    if (sentence_num < 0 || sentence_num > sentence_count) {
        free_sentences(sentences, sentence_count);
        pthread_rwlock_unlock(&entry->rwlock);
        pthread_mutex_unlock(&fm->lock);
        return ERR_INVALID_INDEX;
    }
    
    // Apply word update to the target sentence
    char* new_sentence;
    if (sentence_num == sentence_count) {
        // Appending new sentence
        new_sentence = strdup(content);
    } else {
        new_sentence = apply_word_update(sentences[sentence_num], word_index, content);
        if (!new_sentence) {
            free_sentences(sentences, sentence_count);
            pthread_rwlock_unlock(&entry->rwlock);
            pthread_mutex_unlock(&fm->lock);
            return ERR_INVALID_INDEX;
        }
    }
    
    // Rebuild content with potential sentence splitting
    char* new_content = (char*)malloc(MAX_CONTENT_LEN);
    new_content[0] = '\0';
    
    for (int i = 0; i < sentence_count; i++) {
        if (i == sentence_num) {
            strcat(new_content, new_sentence);
        } else {
            strcat(new_content, sentences[i]);
        }
    }
    
    if (sentence_num == sentence_count) {
        if (sentence_count > 0) strcat(new_content, " ");
        strcat(new_content, new_sentence);
    }
    
    free(entry->content);
    entry->content = new_content;
    free(new_sentence);
    free_sentences(sentences, sentence_count);
    
    // Update sentence count
    entry->sentence_count = parse_sentences(entry->content, &sentences);
    free_sentences(sentences, entry->sentence_count);
    
    // Write to disk
    char path[MAX_PATH_LEN];
    get_file_path(fm, filename, path);
    FILE* fp = fopen(path, "w");
    if (fp) {
        fprintf(fp, "%s", entry->content);
        fclose(fp);
    }
    
    pthread_rwlock_unlock(&entry->rwlock);
    pthread_mutex_unlock(&fm->lock);
    
    LOG_INFO("File '%s' written by %s at sentence %d, word %d", 
             filename, username, sentence_num, word_index);
    return SUCCESS;
}

// Undo last change
int file_undo(FileManager* fm, const char* filename) {
    if (!fm || !filename) return ERR_INVALID_OPERATION;
    
    pthread_mutex_lock(&fm->lock);
    
    FileEntry* entry = find_file(fm, filename);
    if (!entry) {
        pthread_mutex_unlock(&fm->lock);
        return ERR_FILE_NOT_FOUND;
    }
    
    if (!entry->previous_content) {
        pthread_mutex_unlock(&fm->lock);
        return ERR_INVALID_OPERATION;
    }
    
    pthread_rwlock_wrlock(&entry->rwlock);
    
    // Swap content
    char* temp = entry->content;
    entry->content = entry->previous_content;
    entry->previous_content = NULL;
    free(temp);
    
    // Write to disk
    char path[MAX_PATH_LEN];
    get_file_path(fm, filename, path);
    FILE* fp = fopen(path, "w");
    if (fp) {
        fprintf(fp, "%s", entry->content);
        fclose(fp);
    }
    
    pthread_rwlock_unlock(&entry->rwlock);
    pthread_mutex_unlock(&fm->lock);
    
    LOG_INFO("Undo performed on file '%s'", filename);
    return SUCCESS;
}

// Commit entire content atomically; optionally set undo snapshot
int file_commit(FileManager* fm, const char* filename, const char* new_content, int set_undo) {
    if (!fm || !filename || !new_content) return ERR_INVALID_OPERATION;

    pthread_mutex_lock(&fm->lock);

    FileEntry* entry = find_file(fm, filename);
    if (!entry) {
        // Create ephemeral entry if file exists on disk
        char path[MAX_PATH_LEN];
        get_file_path(fm, filename, path);
        FILE* fp = fopen(path, "r");
        if (!fp) { pthread_mutex_unlock(&fm->lock); return ERR_FILE_NOT_FOUND; }
        fclose(fp);
        // Create new entry
        entry = (FileEntry*)malloc(sizeof(FileEntry));
        strncpy(entry->filename, filename, MAX_FILENAME_LEN - 1);
        entry->filename[MAX_FILENAME_LEN - 1] = '\0';
        entry->content = strdup("");
        entry->previous_content = NULL;
        entry->sentence_count = 0;
        entry->locks = NULL;
        pthread_rwlock_init(&entry->rwlock, NULL);
        entry->next = fm->files;
        fm->files = entry;
    }

    pthread_rwlock_wrlock(&entry->rwlock);

    if (set_undo) {
        if (entry->previous_content) free(entry->previous_content);
        entry->previous_content = strdup(entry->content);
    }

    free(entry->content);
    entry->content = strdup(new_content);

    // Update sentence_count
    char** tmp_sents; entry->sentence_count = parse_sentences(entry->content, &tmp_sents);
    free_sentences(tmp_sents, entry->sentence_count);

    // Write to disk
    char path[MAX_PATH_LEN];
    get_file_path(fm, filename, path);
    FILE* out = fopen(path, "w");
    if (out) { fprintf(out, "%s", entry->content); fclose(out); }

    pthread_rwlock_unlock(&entry->rwlock);
    pthread_mutex_unlock(&fm->lock);
    return SUCCESS;
}

// Get file info
int file_get_info(FileManager* fm, const char* filename, long* size, int* word_count, int* char_count) {
    if (!fm || !filename) return ERR_INVALID_OPERATION;
    
    pthread_mutex_lock(&fm->lock);
    
    FileEntry* entry = find_file(fm, filename);
    if (!entry) {
        pthread_mutex_unlock(&fm->lock);
        return ERR_FILE_NOT_FOUND;
    }
    
    pthread_rwlock_rdlock(&entry->rwlock);
    
    if (size) *size = strlen(entry->content);
    if (char_count) *char_count = strlen(entry->content);
    
    if (word_count) {
        char** words;
        *word_count = parse_words(entry->content, &words);
        free_words(words, *word_count);
    }
    
    pthread_rwlock_unlock(&entry->rwlock);
    pthread_mutex_unlock(&fm->lock);
    
    return SUCCESS;
}

// Destroy file manager
void file_manager_destroy(FileManager* fm) {
    if (!fm) return;
    
    pthread_mutex_lock(&fm->lock);
    
    FileEntry* current = fm->files;
    while (current) {
        FileEntry* next = current->next;
        free(current->content);
        if (current->previous_content) free(current->previous_content);
        pthread_rwlock_destroy(&current->rwlock);
        
        SentenceLock* lock = current->locks;
        while (lock) {
            SentenceLock* next_lock = lock->next;
            pthread_mutex_destroy(&lock->mutex);
            free(lock);
            lock = next_lock;
        }
        
        free(current);
        current = next;
    }
    
    pthread_mutex_unlock(&fm->lock);
    pthread_mutex_destroy(&fm->lock);
    free(fm);
}
//---------------------------------------------------------llm code ends here -----------------------------------------------------------