#include "cache.h"
#include "dll.h"
#include "hash_table.h"
#include <stdio.h>
#include <stdlib.h>

typedef struct AdaptiveBucket AdaptiveBucket;

typedef struct AdaptiveNode {
    int key;
    size_t freq;
    AdaptiveBucket *bucket;
    struct AdaptiveNode *lru_prev;
    struct AdaptiveNode *lru_next;
    struct AdaptiveNode *lfu_prev;
    struct AdaptiveNode *lfu_next;
} AdaptiveNode;

struct AdaptiveBucket {
    size_t freq;
    AdaptiveNode *head;
    AdaptiveNode *tail;
    size_t size;
    struct AdaptiveBucket *prev;
    struct AdaptiveBucket *next;
};

/* Recency-ordered ghost list (MRU at head, LRU at tail) backed by DLL + HashTable */
typedef struct GhostQueue {
    DoublyLinkedList *list;
    HashTable *ht;
    size_t capacity;
} GhostQueue;

typedef struct AdaptiveImpl {
    HashTable *ht;
    AdaptiveNode *lru_head;
    AdaptiveNode *lru_tail;
    AdaptiveBucket *head_bucket;
    AdaptiveBucket *tail_bucket;
    GhostQueue *ghost_lru; /* Evicted by LRU decision */
    GhostQueue *ghost_lfu; /* Evicted by LFU decision */
    double w_lru;          /* Preference weight for LRU in [0.05, 0.95] */
} AdaptiveImpl;

static GhostQueue *ghost_create(size_t capacity) {
    GhostQueue *g = calloc(1, sizeof(GhostQueue));
    if (!g) {
        return NULL;
    }
    g->capacity = capacity;
    g->list = dll_create();
    g->ht = ht_create(capacity * 2);
    if (!g->list || !g->ht) {
        dll_destroy(g->list);
        ht_destroy(g->ht);
        free(g);
        return NULL;
    }
    return g;
}

static void ghost_destroy(GhostQueue *g) {
    if (!g) {
        return;
    }
    dll_destroy(g->list);
    ht_destroy(g->ht);
    free(g);
}

static void ghost_clear(GhostQueue *g) {
    dll_destroy(g->list);
    g->list = dll_create();
    ht_clear(g->ht);
}

static bool ghost_contains(const GhostQueue *g, int key) {
    return ht_get(g->ht, key, NULL);
}

static void ghost_remove(GhostQueue *g, int key) {
    void *val = NULL;
    if (ht_remove(g->ht, key, &val)) {
        DLLNode *node = (DLLNode *)val;
        dll_remove_node(g->list, node);
        free(node);
    }
}

static void ghost_push(GhostQueue *g, int key) {
    void *val = NULL;
    if (ht_get(g->ht, key, &val)) {
        /* Bug 2 fix: refresh existing entry to MRU position */
        dll_move_to_front(g->list, (DLLNode *)val);
        return;
    }
    if (g->list->size == g->capacity) {
        DLLNode *old = dll_pop_back(g->list);
        if (old) {
            ht_remove(g->ht, old->key, NULL);
            free(old);
        }
    }
    DLLNode *node = dll_create_node(key);
    if (!node) {
        return;
    }
    dll_push_front(g->list, node);
    ht_put(g->ht, key, node);
}

static AdaptiveBucket *abucket_create(size_t freq) {
    AdaptiveBucket *b = calloc(1, sizeof(AdaptiveBucket));
    if (b) {
        b->freq = freq;
    }
    return b;
}

static void abucket_insert_after(AdaptiveImpl *impl, AdaptiveBucket *after, AdaptiveBucket *new_b) {
    if (!after) {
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

static void abucket_remove_if_empty(AdaptiveImpl *impl, AdaptiveBucket *b) {
    if (!b || b->size > 0) {
        return;
    }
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
    free(b);
}

static void lru_push_front(AdaptiveImpl *impl, AdaptiveNode *n) {
    n->lru_prev = NULL;
    n->lru_next = impl->lru_head;
    if (impl->lru_head) {
        impl->lru_head->lru_prev = n;
    } else {
        impl->lru_tail = n;
    }
    impl->lru_head = n;
}

static void lru_unlink(AdaptiveImpl *impl, AdaptiveNode *n) {
    if (n->lru_prev) {
        n->lru_prev->lru_next = n->lru_next;
    } else {
        impl->lru_head = n->lru_next;
    }
    if (n->lru_next) {
        n->lru_next->lru_prev = n->lru_prev;
    } else {
        impl->lru_tail = n->lru_prev;
    }
    n->lru_prev = NULL;
    n->lru_next = NULL;
}

static void lfu_push_front(AdaptiveBucket *b, AdaptiveNode *n) {
    n->lfu_prev = NULL;
    n->lfu_next = b->head;
    if (b->head) {
        b->head->lfu_prev = n;
    } else {
        b->tail = n;
    }
    b->head = n;
    n->bucket = b;
    b->size++;
}

static void lfu_unlink(AdaptiveBucket *b, AdaptiveNode *n) {
    if (n->lfu_prev) {
        n->lfu_prev->lfu_next = n->lfu_next;
    } else {
        b->head = n->lfu_next;
    }
    if (n->lfu_next) {
        n->lfu_next->lfu_prev = n->lfu_prev;
    } else {
        b->tail = n->lfu_prev;
    }
    n->lfu_prev = NULL;
    n->lfu_next = NULL;
    n->bucket = NULL;
    b->size--;
}

static bool adaptive_access(Cache *self, int key) {
    AdaptiveImpl *impl = (AdaptiveImpl *)self->impl;
    void *val = NULL;

    if (ht_get(impl->ht, key, &val)) {
        AdaptiveNode *node = (AdaptiveNode *)val;

        /* Update LRU position */
        if (impl->lru_head != node) {
            lru_unlink(impl, node);
            lru_push_front(impl, node);
        }

        /* Update LFU bucket */
        AdaptiveBucket *curr_b = node->bucket;
        size_t next_freq = curr_b->freq + 1;
        lfu_unlink(curr_b, node);
        node->freq = next_freq;

        AdaptiveBucket *target = curr_b->next;
        if (!target || target->freq != next_freq) {
            target = abucket_create(next_freq);
            if (!target) {
                node->freq = curr_b->freq;
                lfu_push_front(curr_b, node);
                self->hits++;
                return true;
            }
            abucket_insert_after(impl, curr_b, target);
        }
        lfu_push_front(target, node);
        abucket_remove_if_empty(impl, curr_b);

        self->hits++;
        return true;
    }

    self->misses++;

    /* Update adaptive weight from ghost hits */
    const double lr = 0.05;
    if (ghost_contains(impl->ghost_lru, key)) {
        /* LRU evicted this key too early -> shift weight toward LFU */
        impl->w_lru -= lr;
        if (impl->w_lru < 0.05) {
            impl->w_lru = 0.05;
        }
    } else if (ghost_contains(impl->ghost_lfu, key)) {
        /* LFU evicted this key too early -> shift weight toward LRU */
        impl->w_lru += lr;
        if (impl->w_lru > 0.95) {
            impl->w_lru = 0.95;
        }
    }

    /* Bug 1 fix: remove re-entering key from both ghost lists */
    ghost_remove(impl->ghost_lru, key);
    ghost_remove(impl->ghost_lfu, key);

    /* Evict if full */
    if (self->size == self->capacity) {
        bool use_lru = (impl->w_lru >= 0.5);
        AdaptiveNode *victim = use_lru ? impl->lru_tail
                                       : (impl->head_bucket ? impl->head_bucket->tail : impl->lru_tail);
        if (victim) {
            int victim_key = victim->key;
            AdaptiveBucket *vb = victim->bucket;
            lru_unlink(impl, victim);
            if (vb) {
                lfu_unlink(vb, victim);
                abucket_remove_if_empty(impl, vb);
            }
            ht_remove(impl->ht, victim_key, NULL);
            free(victim);
            self->size--;
            self->evictions++;

            if (use_lru) {
                ghost_push(impl->ghost_lru, victim_key);
            } else {
                ghost_push(impl->ghost_lfu, victim_key);
            }
        }
    }

    AdaptiveNode *node = calloc(1, sizeof(AdaptiveNode));
    if (!node) {
        return false;
    }
    node->key = key;
    node->freq = 1;

    lru_push_front(impl, node);

    AdaptiveBucket *target = impl->head_bucket;
    if (!target || target->freq != 1) {
        target = abucket_create(1);
        if (!target) {
            lru_unlink(impl, node);
            free(node);
            return false;
        }
        abucket_insert_after(impl, NULL, target);
    }
    lfu_push_front(target, node);
    ht_put(impl->ht, key, node);
    self->size++;
    return false;
}

static void adaptive_print_state(const Cache *self) {
    const AdaptiveImpl *impl = (const AdaptiveImpl *)self->impl;
    CacheStats st = cache_get_stats(self);

    printf("Policy: %s (w_LRU=%.2f, mode=%s) | Capacity: %zu/%zu | Hits: %zu | Misses: %zu | Evictions: %zu | Hit Ratio: %.2f%%\n",
           self->name, impl->w_lru, (impl->w_lru >= 0.5) ? "LRU-biased" : "LFU-biased",
           self->size, self->capacity, st.hits, st.misses, st.evictions, st.hit_ratio * 100.0);
    printf("Entries [MRU -> LRU]: [");
    AdaptiveNode *curr = impl->lru_head;
    while (curr) {
        printf("%d(f=%zu)%s", curr->key, curr->freq, curr->lru_next ? ", " : "");
        curr = curr->lru_next;
    }
    printf("]\n");
}

static void adaptive_reset(Cache *self) {
    AdaptiveImpl *impl = (AdaptiveImpl *)self->impl;
    AdaptiveNode *curr = impl->lru_head;
    while (curr) {
        AdaptiveNode *next = curr->lru_next;
        free(curr);
        curr = next;
    }
    impl->lru_head = NULL;
    impl->lru_tail = NULL;

    AdaptiveBucket *b = impl->head_bucket;
    while (b) {
        AdaptiveBucket *next = b->next;
        free(b);
        b = next;
    }
    impl->head_bucket = NULL;
    impl->tail_bucket = NULL;

    ht_clear(impl->ht);
    ghost_clear(impl->ghost_lru);
    ghost_clear(impl->ghost_lfu);
    impl->w_lru = 0.5;
}

static void adaptive_destroy(Cache *self) {
    AdaptiveImpl *impl = (AdaptiveImpl *)self->impl;
    if (impl) {
        adaptive_reset(self);
        ht_destroy(impl->ht);
        ghost_destroy(impl->ghost_lru);
        ghost_destroy(impl->ghost_lfu);
        free(impl);
    }
    free(self);
}

Cache *adaptive_cache_create(int capacity) {
    if (capacity <= 0) {
        return NULL;
    }

    Cache *c = calloc(1, sizeof(Cache));
    AdaptiveImpl *impl = calloc(1, sizeof(AdaptiveImpl));
    if (!c || !impl) {
        free(c);
        free(impl);
        return NULL;
    }

    impl->ht = ht_create((size_t)capacity * 2);
    impl->ghost_lru = ghost_create((size_t)capacity);
    impl->ghost_lfu = ghost_create((size_t)capacity);
    impl->w_lru = 0.5;

    if (!impl->ht || !impl->ghost_lru || !impl->ghost_lfu) {
        ht_destroy(impl->ht);
        ghost_destroy(impl->ghost_lru);
        ghost_destroy(impl->ghost_lfu);
        free(impl);
        free(c);
        return NULL;
    }

    c->name = "Adaptive";
    c->type = POLICY_ADAPTIVE;
    c->capacity = (size_t)capacity;
    c->impl = impl;
    c->access_fn = adaptive_access;
    c->print_state_fn = adaptive_print_state;
    c->reset_fn = adaptive_reset;
    c->destroy_fn = adaptive_destroy;
    return c;
}
