#ifndef CACHE_H
#define CACHE_H

#include <stdbool.h>
#include <stddef.h>

typedef enum {
    POLICY_FIFO = 0,
    POLICY_LRU = 1,
    POLICY_LFU = 2,
    POLICY_ADAPTIVE = 3
} PolicyType;

typedef struct CacheStats {
    size_t hits;
    size_t misses;
    size_t evictions;
    size_t accesses;
    double hit_ratio;
} CacheStats;

typedef struct Cache Cache;

struct Cache {
    const char *name;
    PolicyType type;
    size_t capacity;
    size_t size;
    size_t hits;
    size_t misses;
    size_t evictions;
    void *impl;

    bool (*access_fn)(Cache *self, int key);
    void (*print_state_fn)(const Cache *self);
    void (*reset_fn)(Cache *self);
    void (*destroy_fn)(Cache *self);
};

/**
 * Create a cache with the given policy and capacity.
 * Returns NULL if capacity <= 0 or allocation fails.
 */
Cache *cache_create(PolicyType type, int capacity);

/**
 * Access (or insert) a key in the cache.
 * Returns true on a cache hit, false on a cache miss.
 * Duplicate inserts/accesses are treated as hits and do not create a second entry.
 */
bool cache_access(Cache *c, int key);

/**
 * Print the current cache state and statistics to stdout.
 */
void cache_print_state(const Cache *c);

/**
 * Retrieve current cache statistics.
 */
CacheStats cache_get_stats(const Cache *c);

/**
 * Clear all entries and reset hit/miss/eviction counters.
 */
void cache_reset(Cache *c);

/**
 * Destroy the cache and free all associated memory.
 */
void cache_destroy(Cache *c);

/**
 * Return the human-readable name of a PolicyType.
 */
const char *policy_type_name(PolicyType type);

/* Policy constructors (internal/direct use) */
Cache *fifo_cache_create(int capacity);
Cache *lru_cache_create(int capacity);
Cache *lfu_cache_create(int capacity);
Cache *adaptive_cache_create(int capacity);

#endif /* CACHE_H */
