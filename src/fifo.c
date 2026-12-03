#include "cache.h"
#include "hash_table.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct FifoImpl {
    int *queue;
    size_t head;
    size_t tail;
    HashTable *ht;
} FifoImpl;

static bool fifo_access(Cache *self, int key) {
    FifoImpl *impl = (FifoImpl *)self->impl;

    if (ht_get(impl->ht, key, NULL)) {
        self->hits++;
        return true;
    }

    self->misses++;

    if (self->size == self->capacity) {
        int evicted = impl->queue[impl->head];
        impl->head = (impl->head + 1) % self->capacity;
        ht_remove(impl->ht, evicted, NULL);
        self->size--;
        self->evictions++;
    }

    impl->queue[impl->tail] = key;
    impl->tail = (impl->tail + 1) % self->capacity;
    ht_put(impl->ht, key, (void *)(intptr_t)1);
    self->size++;
    return false;
}

static void fifo_print_state(const Cache *self) {
    const FifoImpl *impl = (const FifoImpl *)self->impl;
    CacheStats st = cache_get_stats(self);

    printf("Policy: %s | Capacity: %zu/%zu | Hits: %zu | Misses: %zu | Evictions: %zu | Hit Ratio: %.2f%%\n",
           self->name, self->size, self->capacity, st.hits, st.misses, st.evictions,
           st.hit_ratio * 100.0);
    printf("Queue [Oldest -> Newest]: [");
    for (size_t i = 0; i < self->size; i++) {
        size_t idx = (impl->head + i) % self->capacity;
        printf("%d%s", impl->queue[idx], (i + 1 < self->size) ? ", " : "");
    }
    printf("]\n");
}

static void fifo_reset(Cache *self) {
    FifoImpl *impl = (FifoImpl *)self->impl;
    impl->head = 0;
    impl->tail = 0;
    ht_clear(impl->ht);
}

static void fifo_destroy(Cache *self) {
    FifoImpl *impl = (FifoImpl *)self->impl;
    if (impl) {
        free(impl->queue);
        ht_destroy(impl->ht);
        free(impl);
    }
    free(self);
}

Cache *fifo_cache_create(int capacity) {
    if (capacity <= 0) {
        return NULL;
    }

    Cache *c = calloc(1, sizeof(Cache));
    FifoImpl *impl = calloc(1, sizeof(FifoImpl));
    if (!c || !impl) {
        free(c);
        free(impl);
        return NULL;
    }

    impl->queue = malloc((size_t)capacity * sizeof(int));
    impl->ht = ht_create((size_t)capacity * 2);
    if (!impl->queue || !impl->ht) {
        free(impl->queue);
        ht_destroy(impl->ht);
        free(impl);
        free(c);
        return NULL;
    }

    c->name = "FIFO";
    c->type = POLICY_FIFO;
    c->capacity = (size_t)capacity;
    c->impl = impl;
    c->access_fn = fifo_access;
    c->print_state_fn = fifo_print_state;
    c->reset_fn = fifo_reset;
    c->destroy_fn = fifo_destroy;
    return c;
}
