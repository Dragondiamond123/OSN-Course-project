#ifndef TRIE_H
#define TRIE_H

#include "common.h"
#include "protocol.h"

#define ALPHABET_SIZE 256

// Trie Node for efficient file search
typedef struct TrieNode {
    struct TrieNode* children[ALPHABET_SIZE];
    int is_end_of_word;
    FileMetadata* file_metadata;
} TrieNode;

// Trie structure
typedef struct {
    TrieNode* root;
    pthread_mutex_t lock;
} Trie;

// Trie operations
Trie* create_trie();
void trie_insert(Trie* trie, const char* filename, FileMetadata* metadata);
FileMetadata* trie_search(Trie* trie, const char* filename);
int trie_delete(Trie* trie, const char* filename);
void trie_get_all_files(Trie* trie, char*** files, int* count);
void trie_destroy(Trie* trie);

#endif // TRIE_H
