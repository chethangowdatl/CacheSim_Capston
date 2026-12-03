#include "cache.h"
#include "dll.h"
#include "hash_table.h"
#include "trace.h"
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

static void test_hash_table(void) {
    HashTable *ht = ht_create(4);
    assert(ht != NULL);
    assert(ht_size(ht) == 0);

    for (int i = 0; i < 100; i++) {
        assert(ht_put(ht, i * 7 - 50, (void *)(intptr_t)(i + 1)));
    }
    assert(ht_size(ht) == 100);

    for (int i = 0; i < 100; i++) {
        void *val = NULL;
        assert(ht_get(ht, i * 7 - 50, &val));
        assert((intptr_t)val == i + 1);
    }

    assert(ht_put(ht, -50, (void *)(intptr_t)999));
    assert(ht_size(ht) == 100);
    void *val = NULL;
    assert(ht_get(ht, -50, &val));
    assert((intptr_t)val == 999);

    assert(ht_remove(ht, -50, &val));
    assert((intptr_t)val == 999);
    assert(!ht_get(ht, -50, NULL));
    assert(!ht_remove(ht, -50, NULL));
    assert(ht_size(ht) == 99);

    ht_clear(ht);
    assert(ht_size(ht) == 0);
    ht_destroy(ht);
    printf("[PASS] test_hash_table\n");
}

static void test_dll(void) {
    DoublyLinkedList *list = dll_create();
    assert(list != NULL);
    assert(list->size == 0);

    DLLNode *n1 = dll_create_node(1);
    DLLNode *n2 = dll_create_node(2);
    DLLNode *n3 = dll_create_node(3);

    dll_push_front(list, n1);
    dll_push_front(list, n2);
    dll_push_front(list, n3);
    assert(list->size == 3);
    assert(list->head == n3 && list->tail == n1);

    dll_move_to_front(list, n1);
    assert(list->head == n1 && list->tail == n2);

    DLLNode *popped = dll_pop_back(list);
    assert(popped == n2);
    free(popped);
    assert(list->size == 2);
    assert(list->tail == n3);

    dll_remove_node(list, n1);
    free(n1);
    assert(list->size == 1);
    assert(list->head == n3 && list->tail == n3);

    dll_destroy(list);
    printf("[PASS] test_dll\n");
}

static void test_edge_cases(void) {
    for (int p = 0; p < 4; p++) {
        /* Invalid capacities */
        assert(cache_create((PolicyType)p, 0) == NULL);
        assert(cache_create((PolicyType)p, -10) == NULL);

        Cache *c = cache_create((PolicyType)p, 2);
        assert(c != NULL);

        /* Duplicate insert should be a hit and keep size == 1 */
        assert(cache_access(c, 42) == false);
        assert(cache_access(c, 42) == true);
        assert(c->size == 1);
        assert(c->hits == 1 && c->misses == 1);
        assert(c->evictions == 0);

        /* Empty and NULL trace handling */
        Trace empty = {NULL, 0, TRACE_UNIFORM, 42};
        CacheStats st = trace_run(c, &empty);
        assert(st.accesses == 0 && st.hit_ratio == 0.0);
        st = trace_run(c, NULL);
        assert(st.accesses == 0 && st.hit_ratio == 0.0);

        cache_destroy(c);
    }
    printf("[PASS] test_edge_cases\n");
}

static void test_hand_computed_traces(void) {
    /* Trace 1: {1, 2, 3, 1} with capacity 2 -> all policies get 0 hits, 4 misses, 2 evictions */
    const int t1[] = {1, 2, 3, 1};
    for (int p = 0; p < 4; p++) {
        Cache *c = cache_create((PolicyType)p, 2);
        for (size_t i = 0; i < 4; i++) {
            cache_access(c, t1[i]);
        }
        assert(c->hits == 0);
        assert(c->misses == 4);
        assert(c->evictions == 2);
        assert(c->size == 2);
        cache_destroy(c);
    }

    /* Trace 2: {1, 1, 2, 3, 1} with capacity 2 -> FIFO/LRU get 1 hit; LFU gets 2 hits */
    const int t2[] = {1, 1, 2, 3, 1};

    Cache *fifo = cache_create(POLICY_FIFO, 2);
    Cache *lru = cache_create(POLICY_LRU, 2);
    Cache *lfu = cache_create(POLICY_LFU, 2);
    for (size_t i = 0; i < 5; i++) {
        cache_access(fifo, t2[i]);
        cache_access(lru, t2[i]);
        cache_access(lfu, t2[i]);
    }
    assert(fifo->hits == 1 && fifo->misses == 4 && fifo->evictions == 2);
    assert(lru->hits == 1 && lru->misses == 4 && lru->evictions == 2);
    assert(lfu->hits == 2 && lfu->misses == 3 && lfu->evictions == 1);

    cache_destroy(fifo);
    cache_destroy(lru);
    cache_destroy(lfu);
    printf("[PASS] test_hand_computed_traces\n");
}

static void test_invariants_under_load(void) {
    /* Verify capacity, hit->no-eviction, and miss==size+evictions across 2000 accesses */
    Trace *t = trace_generate(TRACE_BURSTY, 2000, 100, 50, 99ULL);
    assert(t != NULL);

    for (int p = 0; p < 4; p++) {
        Cache *c = cache_create((PolicyType)p, 16);
        assert(c != NULL);
        for (size_t i = 0; i < t->length; i++) {
            size_t prev_size = c->size;
            size_t prev_evict = c->evictions;
            bool hit = cache_access(c, t->keys[i]);

            assert(c->size <= c->capacity);
            if (hit) {
                assert(c->evictions == prev_evict);
            } else if (prev_size < c->capacity) {
                assert(c->evictions == prev_evict);
                assert(c->size == prev_size + 1);
            } else {
                assert(c->evictions == prev_evict + 1);
                assert(c->size == c->capacity);
            }
            assert(c->hits + c->misses == i + 1);
            assert(c->misses == c->size + c->evictions);
        }
        cache_destroy(c);
    }
    trace_destroy(t);
    printf("[PASS] test_invariants_under_load\n");
}

static void test_lfu_tie_breaking(void) {
    Cache *c = cache_create(POLICY_LFU, 3);
    assert(cache_access(c, 10) == false); /* freq(10)=1 */
    assert(cache_access(c, 10) == true);  /* freq(10)=2 */
    assert(cache_access(c, 20) == false); /* freq(20)=1 */
    assert(cache_access(c, 30) == false); /* freq(30)=1; 20 is older than 30 */

    /* Inserting 40 must evict 20 deterministically */
    assert(cache_access(c, 40) == false);
    assert(cache_access(c, 20) == false); /* 20 was evicted */
    assert(cache_access(c, 10) == true);  /* 10 (freq=2) still cached */
    assert(cache_access(c, 20) == true);  /* 20 was just re-inserted */

    cache_destroy(c);
    printf("[PASS] test_lfu_tie_breaking\n");
}

static void test_adaptive_and_traces(void) {
    Trace *t1 = trace_generate(TRACE_MIXED, 2000, 100, 50, 12345ULL);
    Trace *t2 = trace_generate(TRACE_MIXED, 2000, 100, 50, 12345ULL);
    assert(t1 != NULL && t2 != NULL);
    for (size_t i = 0; i < t1->length; i++) {
        assert(t1->keys[i] == t2->keys[i]);
    }

    Cache *adap = cache_create(POLICY_ADAPTIVE, 16);
    CacheStats st = trace_run(adap, t1);
    assert(st.accesses == 2000);
    assert(st.hit_ratio > 0.1);

    cache_destroy(adap);
    trace_destroy(t1);
    trace_destroy(t2);
    printf("[PASS] test_adaptive_and_traces\n");
}

int main(void) {
    test_hash_table();
    test_dll();
    test_edge_cases();
    test_hand_computed_traces();
    test_invariants_under_load();
    test_lfu_tie_breaking();
    test_adaptive_and_traces();
    printf("All unit tests passed!\n");
    return 0;
}
