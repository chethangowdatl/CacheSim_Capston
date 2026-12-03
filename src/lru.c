#include "cache.h"
#include "dll.h"
#include "hash_table.h"
#include <stdio.h>
#include <stdlib.h>

typedef struct LruImpl {
    DoublyLinkedList *list;
    HashTable *ht;
} LruImpl;

static bool lru_access(Cache *self, int key) {
    LruImpl *impl = (LruImpl *)self->impl;
    void *val = NULL;

    if (ht_get(impl->ht, key, &val)) {
        DLLNode *node = (DLLNode *)val;
        dll_move_to_front(impl->list, node);
        self->hits++;
        return true;
    }

    self->misses++;

    if (self->size == self->capacity) {
        DLLNode *evicted = dll_pop_back(impl->list);
        if (evicted) {
            ht_remove(impl->ht, evicted->key, NULL);
            free(evicted);
            self->size--;
            self->evictions++;
        }
    }

    DLLNode *node = dll_create_node(key);
    if (!node) {
        return false;
    }
    dll_push_front(impl->list, node);
    ht_put(impl->ht, key, node);
    self->size++;
    return false;
}

static void lru_print_state(const Cache *self) {
    const LruImpl *impl = (const LruImpl *)self->impl;
    CacheStats st = cache_get_stats(self);

    printf("Policy: %s | Capacity: %zu/%zu | Hits: %zu | Misses: %zu | Evictions: %zu | Hit Ratio: %.2f%%\n",
           self->name, self->size, self->capacity, st.hits, st.misses, st.evictions,
           st.hit_ratio * 100.0);
    printf("List [MRU -> LRU]: [");
    DLLNode *curr = impl->list->head;
    while (curr) {
        printf("%d%s", curr->key, curr->next ? ", " : "");
        curr = curr->next;
    }
    printf("]\n");
}

static void lru_reset(Cache *self) {
    LruImpl *impl = (LruImpl *)self->impl;
    dll_destroy(impl->list);
    impl->list = dll_create();
    ht_clear(impl->ht);
}

static void lru_destroy(Cache *self) {
    LruImpl *impl = (LruImpl *)self->impl;
    if (impl) {
        dll_destroy(impl->list);
        ht_destroy(impl->ht);
        free(impl);
    }
    free(self);
}

Cache *lru_cache_create(int capacity) {
    if (capacity <= 0) {
        return NULL;
    }

    Cache *c = calloc(1, sizeof(Cache));
    LruImpl *impl = calloc(1, sizeof(LruImpl));
    if (!c || !impl) {
        free(c);
        free(impl);
        return NULL;
    }

    impl->list = dll_create();
    impl->ht = ht_create((size_t)capacity * 2);
    if (!impl->list || !impl->ht) {
        dll_destroy(impl->list);
        ht_destroy(impl->ht);
        free(impl);
        free(c);
        return NULL;
    }

    c->name = "LRU";
    c->type = POLICY_LRU;
    c->capacity = (size_t)capacity;
    c->impl = impl;
    c->access_fn = lru_access;
    c->print_state_fn = lru_print_state;
    c->reset_fn = lru_reset;
    c->destroy_fn = lru_destroy;
    return c;
}
