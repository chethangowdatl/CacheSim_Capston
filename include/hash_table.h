#ifndef HASH_TABLE_H
#define HASH_TABLE_H

#include <stdbool.h>
#include <stddef.h>

typedef struct HashEntry {
    int key;
    void *value;
    struct HashEntry *next;
} HashEntry;

typedef struct HashTable {
    HashEntry **buckets;
    size_t num_buckets;
    size_t size;
} HashTable;

/**
 * Create a hash table with at least initial_capacity buckets (rounded up to power of 2).
 * Returns NULL on allocation failure.
 */
HashTable *ht_create(size_t initial_capacity);

/**
 * Destroy the hash table and free all internal entries (does not free stored value pointers).
 */
void ht_destroy(HashTable *ht);

/**
 * Look up a key in the hash table.
 * If found, stores the associated value in *out_val (if non-NULL) and returns true.
 */
bool ht_get(const HashTable *ht, int key, void **out_val);

/**
 * Insert or update a key-value pair.
 * Returns true on success, false on allocation failure.
 */
bool ht_put(HashTable *ht, int key, void *value);

/**
 * Remove a key from the hash table.
 * If found, stores the removed value in *out_val (if non-NULL) and returns true.
 */
bool ht_remove(HashTable *ht, int key, void **out_val);

/**
 * Return the number of entries currently in the hash table.
 */
size_t ht_size(const HashTable *ht);

/**
 * Remove all entries from the hash table without freeing the bucket array.
 */
void ht_clear(HashTable *ht);

#endif /* HASH_TABLE_H */
