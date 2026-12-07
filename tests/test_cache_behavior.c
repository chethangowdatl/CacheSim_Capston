#include <stdio.h>
#include <stdlib.h>
#include "cache.h"

static int tests_run = 0;
static int tests_failed = 0;

#define CHECK(cond)                                                        \
    do {                                                                   \
        tests_run++;                                                       \
        if (!(cond)) {                                                     \
            tests_failed++;                                                \
            printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);       \
        }                                                                  \
    } while (0)

/* Feed keys to the cache in order */
static void run_keys(Cache *c, const int *keys, int n) {
    for (int i = 0; i < n; i++) {
        cache_access(c, keys[i]);
    }
}

/* Check hits, misses and evictions in one call */
static void check_stats(const Cache *c, size_t hits, size_t misses, size_t evictions) {
    CacheStats st = cache_get_stats(c);
    CHECK(st.hits == hits);
    CHECK(st.misses == misses);
    CHECK(st.evictions == evictions);
}

/* ---------- Construction ---------- */

static void test_rejects_bad_capacity(void) {
    printf("test_rejects_bad_capacity\n");
    CHECK(cache_create(POLICY_FIFO, 0) == NULL);
    CHECK(cache_create(POLICY_LRU, -1) == NULL);
    CHECK(cache_create(POLICY_LFU, 0) == NULL);
    CHECK(cache_create(POLICY_ADAPTIVE, -5) == NULL);
}

static void test_starts_empty(void) {
    printf("test_starts_empty\n");
    Cache *c = cache_create(POLICY_LRU, 3);
    CHECK(c != NULL);
    CHECK(c->size == 0);
    CHECK(c->capacity == 3);
    check_stats(c, 0, 0, 0);
    cache_destroy(c);
}

/* ---------- Hand-computed traces ---------- */

/* Trace 1,2,1,3,2 with capacity 2
 *   FIFO: hits 2, misses 3, evictions 1
 *   LRU : hits 1, misses 4, evictions 2
 *   LFU : hits 1, misses 4, evictions 2
 * FIFO differs from LRU because a hit does not refresh its position. */
static void test_fifo_vs_lru_trace(void) {
    printf("test_fifo_vs_lru_trace\n");
    const int keys[] = {1, 2, 1, 3, 2};
    const int n = 5;

    Cache *fifo = cache_create(POLICY_FIFO, 2);
    run_keys(fifo, keys, n);
    check_stats(fifo, 2, 3, 1);
    cache_destroy(fifo);

    Cache *lru = cache_create(POLICY_LRU, 2);
    run_keys(lru, keys, n);
    check_stats(lru, 1, 4, 2);
    cache_destroy(lru);

    Cache *lfu = cache_create(POLICY_LFU, 2);
    run_keys(lfu, keys, n);
    check_stats(lfu, 1, 4, 2);
    cache_destroy(lfu);
}

/* Trace 1,1,1,2,3,1 with capacity 2
 *   LFU : hits 3, misses 3, evictions 1 (keeps the frequent key 1)
 *   LRU : hits 2, misses 4, evictions 2
 *   FIFO: hits 2, misses 4, evictions 2 */
static void test_lfu_keeps_frequent_key(void) {
    printf("test_lfu_keeps_frequent_key\n");
    const int keys[] = {1, 1, 1, 2, 3, 1};
    const int n = 6;

    Cache *lfu = cache_create(POLICY_LFU, 2);
    run_keys(lfu, keys, n);
    check_stats(lfu, 3, 3, 1);
    cache_destroy(lfu);

    Cache *lru = cache_create(POLICY_LRU, 2);
    run_keys(lru, keys, n);
    check_stats(lru, 2, 4, 2);
    cache_destroy(lru);

    Cache *fifo = cache_create(POLICY_FIFO, 2);
    run_keys(fifo, keys, n);
    check_stats(fifo, 2, 4, 2);
    cache_destroy(fifo);
}

/* Trace 1,2,1,3,2 with capacity 2, computed by hand from the adaptive code
 * with w_LRU = 0.5 at start: hits 1, misses 4, evictions 2. */
static void test_adaptive_hand_trace(void) {
    printf("test_adaptive_hand_trace\n");
    const int keys[] = {1, 2, 1, 3, 2};
    Cache *ad = cache_create(POLICY_ADAPTIVE, 2);
    run_keys(ad, keys, 5);
    check_stats(ad, 1, 4, 2);
    cache_destroy(ad);
}

/* ---------- Duplicate and special keys ---------- */

static void test_duplicate_is_hit_not_second_entry(void) {
    printf("test_duplicate_is_hit_not_second_entry\n");
    const PolicyType types[] = {POLICY_FIFO, POLICY_LRU, POLICY_LFU, POLICY_ADAPTIVE};
    for (int i = 0; i < 4; i++) {
        Cache *c = cache_create(types[i], 3);
        CHECK(cache_access(c, 7) == false);   /* first access: miss */
        CHECK(cache_access(c, 7) == true);    /* second access: hit */
        CHECK(c->size == 1);
        check_stats(c, 1, 1, 0);
        cache_destroy(c);
    }
}

static void test_zero_and_negative_keys(void) {
    printf("test_zero_and_negative_keys\n");
    Cache *c = cache_create(POLICY_LRU, 4);
    CHECK(cache_access(c, 0) == false);
    CHECK(cache_access(c, -1) == false);
    CHECK(cache_access(c, -1) == true);
    CHECK(cache_access(c, 0) == true);
    CHECK(c->size == 2);
    check_stats(c, 2, 2, 0);
    cache_destroy(c);
}

/* ---------- Looping trace (LRU and FIFO weakness) ---------- */

static void test_loop_smaller_than_cache(void) {
    printf("test_loop_smaller_than_cache\n");
    int keys[50];
    for (int i = 0; i < 50; i++) {
        keys[i] = i % 10;   /* loop over 10 keys, repeated 5 times */
    }

    /* Capacity 5 is smaller than the loop: LRU and FIFO never hit */
    Cache *lru = cache_create(POLICY_LRU, 5);
    run_keys(lru, keys, 50);
    check_stats(lru, 0, 50, 45);
    cache_destroy(lru);

    Cache *fifo = cache_create(POLICY_FIFO, 5);
    run_keys(fifo, keys, 50);
    check_stats(fifo, 0, 50, 45);
    cache_destroy(fifo);

    /* Capacity 10 fits the loop: 10 misses, then 40 hits, no evictions */
    Cache *big = cache_create(POLICY_LRU, 10);
    run_keys(big, keys, 50);
    check_stats(big, 40, 10, 0);
    cache_destroy(big);
}

/* ---------- Reset ---------- */

static void test_reset_clears_state(void) {
    printf("test_reset_clears_state\n");
    Cache *c = cache_create(POLICY_LFU, 2);
    cache_access(c, 1);
    cache_access(c, 1);
    cache_access(c, 2);
    cache_reset(c);

    CHECK(c->size == 0);
    check_stats(c, 0, 0, 0);
    CHECK(cache_access(c, 1) == false);   /* key 1 must be gone */
    cache_destroy(c);
}

/* ---------- Invariants on a random trace ---------- */

/* Simple LCG so results do not depend on the platform's rand() */
static unsigned int lcg_state = 42;
static int lcg_next(int universe) {
    lcg_state = lcg_state * 1103515245u + 12345u;
    return (int)((lcg_state >> 16) % (unsigned int)universe);
}

static void test_invariants_random_trace(void) {
    printf("test_invariants_random_trace\n");
    const PolicyType types[] = {POLICY_FIFO, POLICY_LRU, POLICY_LFU, POLICY_ADAPTIVE};
    const char *names[] = {"FIFO", "LRU", "LFU", "Adaptive"};

    for (int p = 0; p < 4; p++) {
        lcg_state = 42;
        Cache *c = cache_create(types[p], 8);
        size_t n = 5000;
        for (size_t i = 0; i < n; i++) {
            size_t evict_before = cache_get_stats(c).evictions;
            bool hit = cache_access(c, lcg_next(40));

            CHECK(c->size <= c->capacity);
            if (hit) {
                /* A hit must never cause an eviction */
                CHECK(cache_get_stats(c).evictions == evict_before);
            }
        }
        CacheStats st = cache_get_stats(c);
        CHECK(st.hits + st.misses == n);
        /* Starting empty, every eviction removes an entry that was inserted */
        CHECK(st.evictions == st.misses - c->size);
        if (tests_failed) {
            printf("  (policy %s)\n", names[p]);
        }
        cache_destroy(c);
    }
}

/* LRU is a stack algorithm: a bigger cache never hits less */
static void test_lru_monotonic_in_capacity(void) {
    printf("test_lru_monotonic_in_capacity\n");
    int keys[5000];
    lcg_state = 7;
    for (int i = 0; i < 5000; i++) {
        keys[i] = lcg_next(50);
    }

    size_t prev_hits = 0;
    for (int cap = 1; cap <= 50; cap++) {
        Cache *c = cache_create(POLICY_LRU, cap);
        run_keys(c, keys, 5000);
        size_t hits = cache_get_stats(c).hits;
        CHECK(hits >= prev_hits);
        prev_hits = hits;
        cache_destroy(c);
    }
}

/* ---------- Driver ---------- */

int main(void) {
    test_rejects_bad_capacity();
    test_starts_empty();
    test_fifo_vs_lru_trace();
    test_lfu_keeps_frequent_key();
    test_adaptive_hand_trace();
    test_duplicate_is_hit_not_second_entry();
    test_zero_and_negative_keys();
    test_loop_smaller_than_cache();
    test_reset_clears_state();
    test_invariants_random_trace();
    test_lru_monotonic_in_capacity();

    printf("\n%d checks, %d failed\n", tests_run, tests_failed);
    return tests_failed ? 1 : 0;
}