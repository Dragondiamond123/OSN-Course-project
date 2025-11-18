#include "../include/trie.h"
#include <stdlib.h>
#include <string.h>
//---------------------------------------------------------llm code starts here ---------------------------------------------------------
// Create a new trie node
static TrieNode* create_trie_node() {
    TrieNode* node = (TrieNode*)malloc(sizeof(TrieNode));
    if (node) {
        node->is_end_of_word = 0;
        node->file_metadata = NULL;
        for (int i = 0; i < ALPHABET_SIZE; i++) {
            node->children[i] = NULL;
        }
    }
    return node;
}

// Create a new trie
Trie* create_trie() {
    Trie* trie = (Trie*)malloc(sizeof(Trie));
    if (trie) {
        trie->root = create_trie_node();
        pthread_mutex_init(&trie->lock, NULL);
    }
    return trie;
}

// Insert a filename into the trie
void trie_insert(Trie* trie, const char* filename, FileMetadata* metadata) {
    if (!trie || !filename) return;
    
    pthread_mutex_lock(&trie->lock);
    
    TrieNode* current = trie->root;
    for (int i = 0; filename[i] != '\0'; i++) {
        int index = (unsigned char)filename[i];
        if (!current->children[index]) {
            current->children[index] = create_trie_node();
        }
        current = current->children[index];
    }
    
    current->is_end_of_word = 1;
    current->file_metadata = metadata;
    
    pthread_mutex_unlock(&trie->lock);
    LOG_DEBUG("Inserted file '%s' into trie", filename);
}

// Search for a filename in the trie - O(m) where m is length of filename
FileMetadata* trie_search(Trie* trie, const char* filename) {
    if (!trie || !filename) return NULL;
    
    pthread_mutex_lock(&trie->lock);
    
    TrieNode* current = trie->root;
    for (int i = 0; filename[i] != '\0'; i++) {
        int index = (unsigned char)filename[i];
        if (!current->children[index]) {
            pthread_mutex_unlock(&trie->lock);
            return NULL;
        }
        current = current->children[index];
    }
    
    FileMetadata* result = NULL;
    if (current->is_end_of_word) {
        result = current->file_metadata;
    }
    
    pthread_mutex_unlock(&trie->lock);
    return result;
}

// Helper function to check if a node is empty
static int is_empty_node(TrieNode* node) {
    for (int i = 0; i < ALPHABET_SIZE; i++) {
        if (node->children[i]) return 0;
    }
    return 1;
}

// Recursive helper to delete a key from trie
static TrieNode* trie_delete_helper(TrieNode* node, const char* filename, int depth) {
    if (!node) return NULL;
    
    // Base case: reached end of filename
    if (filename[depth] == '\0') {
        if (node->is_end_of_word) {
            node->is_end_of_word = 0;
            node->file_metadata = NULL;
        }
        
        // If node is empty and not end of another word, delete it
        if (is_empty_node(node)) {
            free(node);
            node = NULL;
        }
        return node;
    }
    
    // Recursive case
    int index = (unsigned char)filename[depth];
    node->children[index] = trie_delete_helper(node->children[index], filename, depth + 1);
    
    // If node has no children and is not end of word, delete it
    if (is_empty_node(node) && !node->is_end_of_word) {
        free(node);
        node = NULL;
    }
    
    return node;
}

// Delete a filename from the trie
int trie_delete(Trie* trie, const char* filename) {
    if (!trie || !filename) return -1;
    
    pthread_mutex_lock(&trie->lock);
    trie->root = trie_delete_helper(trie->root, filename, 0);
    pthread_mutex_unlock(&trie->lock);
    
    LOG_DEBUG("Deleted file '%s' from trie", filename);
    return 0;
}

// Helper to collect all files
static void collect_files(TrieNode* node, char* prefix, int level, char*** files, int* count) {
    if (!node) return;
    
    if (node->is_end_of_word) {
        prefix[level] = '\0';
        (*files)[*count] = strdup(prefix);
        (*count)++;
    }
    
    for (int i = 0; i < ALPHABET_SIZE; i++) {
        if (node->children[i]) {
            prefix[level] = (char)i;
            collect_files(node->children[i], prefix, level + 1, files, count);
        }
    }
}

// Get all files from trie
void trie_get_all_files(Trie* trie, char*** files, int* count) {
    if (!trie || !files || !count) return;
    
    pthread_mutex_lock(&trie->lock);
    
    *files = (char**)malloc(MAX_FILES_PER_SS * sizeof(char*));
    *count = 0;
    
    char prefix[MAX_FILENAME_LEN];
    collect_files(trie->root, prefix, 0, files, count);
    
    pthread_mutex_unlock(&trie->lock);
}

// Recursive helper to destroy trie
static void destroy_trie_node(TrieNode* node) {
    if (!node) return;
    
    for (int i = 0; i < ALPHABET_SIZE; i++) {
        if (node->children[i]) {
            destroy_trie_node(node->children[i]);
        }
    }
    free(node);
}

// Destroy the trie
void trie_destroy(Trie* trie) {
    if (!trie) return;
    
    pthread_mutex_lock(&trie->lock);
    destroy_trie_node(trie->root);
    pthread_mutex_unlock(&trie->lock);
    
    pthread_mutex_destroy(&trie->lock);
    free(trie);
}
//---------------------------------------------------------llm code ends here -----------------------------------------------------------