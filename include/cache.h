#ifndef CACHE_H
#define CACHE_H

#include "common.h"
#include "protocol.h"

#define CACHE_SIZE 100

// Cache Entry for LRU cache
typedef struct CacheEntry {
    char key[MAX_FILENAME_LEN];
    FileMetadata* metadata;
    time_t timestamp;
    struct CacheEntry* prev;
    struct CacheEntry* next;
} CacheEntry;

// LRU Cache structure
typedef struct {
    CacheEntry* head;
    CacheEntry* tail;
    CacheEntry* entries[CACHE_SIZE];
    int size;
    pthread_mutex_t lock;
} LRUCache;

// Cache operations
LRUCache* create_cache();
FileMetadata* cache_get(LRUCache* cache, const char* key);
void cache_put(LRUCache* cache, const char* key, FileMetadata* metadata);
void cache_remove(LRUCache* cache, const char* key);
void cache_destroy(LRUCache* cache);

#endif // CACHE_H
