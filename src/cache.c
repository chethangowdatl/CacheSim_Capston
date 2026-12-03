#include "cache.h"
#include <stdio.h>

Cache *cache_create(PolicyType type, int capacity) {
    if (capacity <= 0) {
        return NULL;
    }
    switch (type) {
        case POLICY_FIFO:
            return fifo_cache_create(capacity);
        case POLICY_LRU:
            return lru_cache_create(capacity);
        case POLICY_LFU:
            return lfu_cache_create(capacity);
        case POLICY_ADAPTIVE:
            return adaptive_cache_create(capacity);
        default:
            return NULL;
    }
}

bool cache_access(Cache *c, int key) {
    if (!c || !c->access_fn) {
        return false;
    }
    return c->access_fn(c, key);
}

void cache_print_state(const Cache *c) {
    if (!c) {
        printf("(No active cache)\n");
        return;
    }
    if (c->print_state_fn) {
        c->print_state_fn(c);
    }
}

CacheStats cache_get_stats(const Cache *c) {
    CacheStats stats = {0, 0, 0, 0, 0.0};
    if (!c) {
        return stats;
    }
    stats.hits = c->hits;
    stats.misses = c->misses;
    stats.evictions = c->evictions;
    stats.accesses = c->hits + c->misses;
    stats.hit_ratio = (stats.accesses > 0)
                          ? ((double)stats.hits / (double)stats.accesses)
                          : 0.0;
    return stats;
}

void cache_reset(Cache *c) {
    if (!c) {
        return;
    }
    if (c->reset_fn) {
        c->reset_fn(c);
    }
    c->size = 0;
    c->hits = 0;
    c->misses = 0;
    c->evictions = 0;
}

void cache_destroy(Cache *c) {
    if (!c) {
        return;
    }
    if (c->destroy_fn) {
        c->destroy_fn(c);
    }
}

const char *policy_type_name(PolicyType type) {
    switch (type) {
        case POLICY_FIFO:     return "FIFO";
        case POLICY_LRU:      return "LRU";
        case POLICY_LFU:      return "LFU";
        case POLICY_ADAPTIVE: return "Adaptive";
        default:              return "Unknown";
    }
}
