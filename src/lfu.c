#include "cache.h"
#include "dll.h"
#include "hash_table.h"
#include <stdio.h>
#include <stdlib.h>

typedef struct FreqBucket {
    size_t freq;
    DoublyLinkedList *items;
    struct FreqBucket *prev;
    struct FreqBucket *next;
} FreqBucket;

typedef struct LfuImpl {
    HashTable *ht;
    FreqBucket *head_bucket; /* Always holds the minimum active frequency */
    FreqBucket *tail_bucket;
} LfuImpl;

static FreqBucket *bucket_create(size_t freq) {
    FreqBucket *b = malloc(sizeof(FreqBucket));
    if (!b) {
        return NULL;
    }
    b->freq = freq;
    b->items = dll_create();
    if (!b->items) {
        free(b);
        return NULL;
    }
    b->prev = NULL;
    b->next = NULL;
    return b;
}

static void bucket_destroy(FreqBucket *b) {
    if (!b) {
        return;
    }
    dll_destroy(b->items);
    free(b);
}

static void bucket_insert_after(LfuImpl *impl, FreqBucket *after, FreqBucket *new_b) {
    if (!after) {
        /* Insert at front (new minimum frequency) */
        new_b->prev = NULL;
        new_b->next = impl->head_bucket;
        if (impl->head_bucket) {
            impl->head_bucket->prev = new_b;
        } else {
            impl->tail_bucket = new_b;
        }
        impl->head_bucket = new_b;
    } else {
        new_b->prev = after;
        new_b->next = after->next;
        if (after->next) {
            after->next->prev = new_b;
        } else {
            impl->tail_bucket = new_b;
        }
        after->next = new_b;
    }
}

static void bucket_remove(LfuImpl *impl, FreqBucket *b) {
    if (b->prev) {
        b->prev->next = b->next;
    } else {
        impl->head_bucket = b->next;
    }
    if (b->next) {
        b->next->prev = b->prev;
    } else {
        impl->tail_bucket = b->prev;
    }
    bucket_destroy(b);
}

static bool lfu_access(Cache *self, int key) {
    LfuImpl *impl = (LfuImpl *)self->impl;
    void *val = NULL;

    if (ht_get(impl->ht, key, &val)) {
        DLLNode *node = (DLLNode *)val;
        FreqBucket *curr_b = (FreqBucket *)node->bucket;
        size_t next_freq = curr_b->freq + 1;

        dll_remove_node(curr_b->items, node);
        node->freq = next_freq;

        FreqBucket *target = curr_b->next;
        if (!target || target->freq != next_freq) {
            target = bucket_create(next_freq);
            if (!target) {
                /* Restore node on OOM */
                node->freq = curr_b->freq;
                dll_push_front(curr_b->items, node);
                return true;
            }
            bucket_insert_after(impl, curr_b, target);
        }

        dll_push_front(target->items, node);
        node->bucket = target;

        if (curr_b->items->size == 0) {
            bucket_remove(impl, curr_b);
        }

        self->hits++;
        return true;
    }

    self->misses++;

    if (self->size == self->capacity) {
        FreqBucket *min_b = impl->head_bucket;
        if (min_b) {
            /* Deterministic tie-breaking: evict LRU (tail) within the min-frequency bucket */
            DLLNode *evicted = dll_pop_back(min_b->items);
            if (evicted) {
                ht_remove(impl->ht, evicted->key, NULL);
                free(evicted);
                self->size--;
                self->evictions++;
            }
            if (min_b->items->size == 0) {
                bucket_remove(impl, min_b);
            }
        }
    }

    DLLNode *node = dll_create_node(key);
    if (!node) {
        return false;
    }

    FreqBucket *target = impl->head_bucket;
    if (!target || target->freq != 1) {
        target = bucket_create(1);
        if (!target) {
            free(node);
            return false;
        }
        bucket_insert_after(impl, NULL, target);
    }

    dll_push_front(target->items, node);
    node->bucket = target;
    ht_put(impl->ht, key, node);
    self->size++;
    return false;
}

static void lfu_print_state(const Cache *self) {
    const LfuImpl *impl = (const LfuImpl *)self->impl;
    CacheStats st = cache_get_stats(self);

    printf("Policy: %s | Capacity: %zu/%zu | Hits: %zu | Misses: %zu | Evictions: %zu | Hit Ratio: %.2f%%\n",
           self->name, self->size, self->capacity, st.hits, st.misses, st.evictions,
           st.hit_ratio * 100.0);
    printf("Buckets [MinFreq -> MaxFreq, each MRU -> LRU]:\n");
    if (!impl->head_bucket) {
        printf("  (empty)\n");
        return;
    }
    FreqBucket *b = impl->head_bucket;
    while (b) {
        printf("  freq=%zu: [", b->freq);
        DLLNode *curr = b->items->head;
        while (curr) {
            printf("%d%s", curr->key, curr->next ? ", " : "");
            curr = curr->next;
        }
        printf("]\n");
        b = b->next;
    }
}

static void lfu_reset(Cache *self) {
    LfuImpl *impl = (LfuImpl *)self->impl;
    FreqBucket *b = impl->head_bucket;
    while (b) {
        FreqBucket *next = b->next;
        bucket_destroy(b);
        b = next;
    }
    impl->head_bucket = NULL;
    impl->tail_bucket = NULL;
    ht_clear(impl->ht);
}

static void lfu_destroy(Cache *self) {
    LfuImpl *impl = (LfuImpl *)self->impl;
    if (impl) {
        lfu_reset(self);
        ht_destroy(impl->ht);
        free(impl);
    }
    free(self);
}

Cache *lfu_cache_create(int capacity) {
    if (capacity <= 0) {
        return NULL;
    }

    Cache *c = calloc(1, sizeof(Cache));
    LfuImpl *impl = calloc(1, sizeof(LfuImpl));
    if (!c || !impl) {
        free(c);
        free(impl);
        return NULL;
    }

    impl->ht = ht_create((size_t)capacity * 2);
    if (!impl->ht) {
        free(impl);
        free(c);
        return NULL;
    }

    c->name = "LFU";
    c->type = POLICY_LFU;
    c->capacity = (size_t)capacity;
    c->impl = impl;
    c->access_fn = lfu_access;
    c->print_state_fn = lfu_print_state;
    c->reset_fn = lfu_reset;
    c->destroy_fn = lfu_destroy;
    return c;
}
