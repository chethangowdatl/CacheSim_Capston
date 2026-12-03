#include "hash_table.h"
#include <stdint.h>
#include <stdlib.h>

static uint32_t hash_int(int key) {
    uint32_t x = (uint32_t)key;
    x ^= x >> 16;
    x *= 0x85ebca6bU;
    x ^= x >> 13;
    x *= 0xc2b2ae35U;
    x ^= x >> 16;
    return x;
}

static size_t next_pow2(size_t n) {
    size_t p = 16;
    while (p < n && p <= SIZE_MAX / 2) {
        p <<= 1;
    }
    return p;
}

static bool ht_resize(HashTable *ht, size_t new_num_buckets) {
    HashEntry **new_buckets = calloc(new_num_buckets, sizeof(HashEntry *));
    if (!new_buckets) {
        return false;
    }

    size_t mask = new_num_buckets - 1;
    for (size_t i = 0; i < ht->num_buckets; i++) {
        HashEntry *entry = ht->buckets[i];
        while (entry) {
            HashEntry *next = entry->next;
            size_t idx = (size_t)hash_int(entry->key) & mask;
            entry->next = new_buckets[idx];
            new_buckets[idx] = entry;
            entry = next;
        }
    }

    free(ht->buckets);
    ht->buckets = new_buckets;
    ht->num_buckets = new_num_buckets;
    return true;
}

HashTable *ht_create(size_t initial_capacity) {
    HashTable *ht = malloc(sizeof(HashTable));
    if (!ht) {
        return NULL;
    }

    size_t num_buckets = next_pow2(initial_capacity);
    ht->buckets = calloc(num_buckets, sizeof(HashEntry *));
    if (!ht->buckets) {
        free(ht);
        return NULL;
    }

    ht->num_buckets = num_buckets;
    ht->size = 0;
    return ht;
}

void ht_destroy(HashTable *ht) {
    if (!ht) {
        return;
    }
    ht_clear(ht);
    free(ht->buckets);
    free(ht);
}

bool ht_get(const HashTable *ht, int key, void **out_val) {
    if (!ht || ht->num_buckets == 0) {
        return false;
    }
    size_t idx = (size_t)hash_int(key) & (ht->num_buckets - 1);
    HashEntry *entry = ht->buckets[idx];
    while (entry) {
        if (entry->key == key) {
            if (out_val) {
                *out_val = entry->value;
            }
            return true;
        }
        entry = entry->next;
    }
    return false;
}

bool ht_put(HashTable *ht, int key, void *value) {
    if (!ht) {
        return false;
    }

    size_t idx = (size_t)hash_int(key) & (ht->num_buckets - 1);
    HashEntry *entry = ht->buckets[idx];
    while (entry) {
        if (entry->key == key) {
            entry->value = value;
            return true;
        }
        entry = entry->next;
    }

    /* Resize when load factor exceeds 0.75 */
    if ((ht->size + 1) * 4 > ht->num_buckets * 3) {
        if (ht->num_buckets <= SIZE_MAX / 2) {
            ht_resize(ht, ht->num_buckets * 2);
            idx = (size_t)hash_int(key) & (ht->num_buckets - 1);
        }
    }

    HashEntry *new_entry = malloc(sizeof(HashEntry));
    if (!new_entry) {
        return false;
    }
    new_entry->key = key;
    new_entry->value = value;
    new_entry->next = ht->buckets[idx];
    ht->buckets[idx] = new_entry;
    ht->size++;
    return true;
}

bool ht_remove(HashTable *ht, int key, void **out_val) {
    if (!ht || ht->num_buckets == 0) {
        return false;
    }
    size_t idx = (size_t)hash_int(key) & (ht->num_buckets - 1);
    HashEntry *prev = NULL;
    HashEntry *entry = ht->buckets[idx];
    while (entry) {
        if (entry->key == key) {
            if (prev) {
                prev->next = entry->next;
            } else {
                ht->buckets[idx] = entry->next;
            }
            if (out_val) {
                *out_val = entry->value;
            }
            free(entry);
            ht->size--;
            return true;
        }
        prev = entry;
        entry = entry->next;
    }
    return false;
}

size_t ht_size(const HashTable *ht) {
    return ht ? ht->size : 0;
}

void ht_clear(HashTable *ht) {
    if (!ht) {
        return;
    }
    for (size_t i = 0; i < ht->num_buckets; i++) {
        HashEntry *entry = ht->buckets[i];
        while (entry) {
            HashEntry *next = entry->next;
            free(entry);
            entry = next;
        }
        ht->buckets[i] = NULL;
    }
    ht->size = 0;
}
