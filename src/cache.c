#include "../include/cache.h"
#include <stdlib.h>
#include <string.h>
//---------------------------------------------------------llm code starts here ---------------------------------------------------------
// Hash function for cache
static unsigned int hash(const char* key) {
    unsigned int hash = 5381;
    int c;
    while ((c = *key++)) {
        hash = ((hash << 5) + hash) + c;
    }
    return hash % CACHE_SIZE;
}

// Create a new cache
LRUCache* create_cache() {
    LRUCache* cache = (LRUCache*)malloc(sizeof(LRUCache));
    if (cache) {
        cache->head = NULL;
        cache->tail = NULL;
        cache->size = 0;
        memset(cache->entries, 0, sizeof(cache->entries));
        pthread_mutex_init(&cache->lock, NULL);
    }
    return cache;
}

// Move entry to front (most recently used)
static void move_to_front(LRUCache* cache, CacheEntry* entry) {
    if (cache->head == entry) return;
    
    // Remove from current position
    if (entry->prev) entry->prev->next = entry->next;
    if (entry->next) entry->next->prev = entry->prev;
    if (cache->tail == entry) cache->tail = entry->prev;
    
    // Move to front
    entry->prev = NULL;
    entry->next = cache->head;
    if (cache->head) cache->head->prev = entry;
    cache->head = entry;
    if (!cache->tail) cache->tail = entry;
}

// Remove least recently used entry
static void remove_lru(LRUCache* cache) {
    if (!cache->tail) return;
    
    CacheEntry* lru = cache->tail;
    cache->tail = lru->prev;
    if (cache->tail) cache->tail->next = NULL;
    if (cache->head == lru) cache->head = NULL;
    
    // Remove from hash table
    unsigned int idx = hash(lru->key);
    cache->entries[idx] = NULL;
    
    free(lru);
    cache->size--;
}

// Get value from cache
FileMetadata* cache_get(LRUCache* cache, const char* key) {
    if (!cache || !key) return NULL;
    
    pthread_mutex_lock(&cache->lock);
    
    unsigned int idx = hash(key);
    CacheEntry* entry = cache->entries[idx];
    
    if (entry && strcmp(entry->key, key) == 0) {
        move_to_front(cache, entry);
        entry->timestamp = time(NULL);
        pthread_mutex_unlock(&cache->lock);
        LOG_DEBUG("Cache HIT for '%s'", key);
        return entry->metadata;
    }
    
    pthread_mutex_unlock(&cache->lock);
    LOG_DEBUG("Cache MISS for '%s'", key);
    return NULL;
}

// Put value into cache
void cache_put(LRUCache* cache, const char* key, FileMetadata* metadata) {
    if (!cache || !key || !metadata) return;
    
    pthread_mutex_lock(&cache->lock);
    
    unsigned int idx = hash(key);
    CacheEntry* entry = cache->entries[idx];
    
    // Update existing entry
    if (entry && strcmp(entry->key, key) == 0) {
        entry->metadata = metadata;
        entry->timestamp = time(NULL);
        move_to_front(cache, entry);
        pthread_mutex_unlock(&cache->lock);
        return;
    }
    
    // Create new entry
    CacheEntry* new_entry = (CacheEntry*)malloc(sizeof(CacheEntry));
    strncpy(new_entry->key, key, MAX_FILENAME_LEN - 1);
    new_entry->key[MAX_FILENAME_LEN - 1] = '\0';
    new_entry->metadata = metadata;
    new_entry->timestamp = time(NULL);
    new_entry->prev = NULL;
    new_entry->next = cache->head;
    
    if (cache->head) cache->head->prev = new_entry;
    cache->head = new_entry;
    if (!cache->tail) cache->tail = new_entry;
    
    cache->entries[idx] = new_entry;
    cache->size++;
    
    // Remove LRU if cache is full
    if (cache->size > CACHE_SIZE) {
        remove_lru(cache);
    }
    
    pthread_mutex_unlock(&cache->lock);
    LOG_DEBUG("Cache PUT for '%s'", key);
}

// Remove entry from cache
void cache_remove(LRUCache* cache, const char* key) {
    if (!cache || !key) return;
    
    pthread_mutex_lock(&cache->lock);
    
    unsigned int idx = hash(key);
    CacheEntry* entry = cache->entries[idx];
    
    if (entry && strcmp(entry->key, key) == 0) {
        if (entry->prev) entry->prev->next = entry->next;
        if (entry->next) entry->next->prev = entry->prev;
        if (cache->head == entry) cache->head = entry->next;
        if (cache->tail == entry) cache->tail = entry->prev;
        
        cache->entries[idx] = NULL;
        free(entry);
        cache->size--;
        LOG_DEBUG("Cache REMOVE for '%s'", key);
    }
    
    pthread_mutex_unlock(&cache->lock);
}

// Destroy cache
void cache_destroy(LRUCache* cache) {
    if (!cache) return;
    
    pthread_mutex_lock(&cache->lock);
    
    CacheEntry* current = cache->head;
    while (current) {
        CacheEntry* next = current->next;
        free(current);
        current = next;
    }
    
    pthread_mutex_unlock(&cache->lock);
    pthread_mutex_destroy(&cache->lock);
    free(cache);
}
//---------------------------------------------------------llm code ends here -----------------------------------------------------------