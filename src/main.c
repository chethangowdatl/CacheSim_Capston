#include "cache.h"
#include "trace.h"
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef enum {
    READ_OK = 0,
    READ_EMPTY = 1,
    READ_INVALID = 2,
    READ_EOF = 3
} ReadStatus;

static ReadStatus read_int_prompt(const char *prompt, int *out_val) {
    char buf[128];
    printf("%s", prompt);
    if (!fgets(buf, sizeof(buf), stdin)) {
        return READ_EOF;
    }
    /* Flush remainder of line if input exceeded buffer */
    if (!strchr(buf, '\n')) {
        int ch;
        while ((ch = getchar()) != '\n' && ch != EOF) {
        }
    }
    const char *p = buf;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') {
        p++;
    }
    if (*p == '\0') {
        return READ_EMPTY;
    }
    char *end = NULL;
    errno = 0;
    long val = strtol(p, &end, 10);
    if (errno != 0 || end == p) {
        return READ_INVALID;
    }
    while (*end == ' ' || *end == '\t' || *end == '\r' || *end == '\n') {
        end++;
    }
    if (*end != '\0' || val < INT_MIN || val > INT_MAX) {
        return READ_INVALID;
    }
    *out_val = (int)val;
    return READ_OK;
}

static bool select_policy(PolicyType *out_policy) {
    printf("Select policy:\n");
    printf("  1. FIFO\n");
    printf("  2. LRU\n");
    printf("  3. LFU\n");
    printf("  4. Adaptive (LRU/LFU Ghost-Regret)\n");
    int choice = 0;
    if (read_int_prompt("Choice [1-4]: ", &choice) != READ_OK || choice < 1 || choice > 4) {
        printf("Invalid policy choice.\n");
        return false;
    }
    *out_policy = (PolicyType)(choice - 1);
    return true;
}

static void print_menu(const Cache *cache, const Trace *trace) {
    printf("\n================ CacheSim Menu ================\n");
    if (cache) {
        printf("Active Cache : %s (size %zu/%zu)\n",
               cache->name, cache->size, cache->capacity);
    } else {
        printf("Active Cache : None\n");
    }
    if (trace) {
        printf("Active Trace : %s (len=%zu, seed=%llu)\n",
               trace_type_name(trace->type), trace->length,
               (unsigned long long)trace->seed);
    } else {
        printf("Active Trace : None\n");
    }
    printf("-----------------------------------------------\n");
    printf("1. Create a cache of size N\n");
    printf("2. Insert or access a key\n");
    printf("3. Show cache state\n");
    printf("4. Generate a workload trace\n");
    printf("5. Run policy (or all policies) on active trace\n");
    printf("6. Run full experiment suite & export CSV\n");
    printf("0. Exit\n");
    printf("===============================================\n");
}

int main(int argc, char **argv) {
    if (argc > 1 && strcmp(argv[1], "--experiment") == 0) {
        const char *csv = (argc > 2) ? argv[2] : "results/experiment_results.csv";
        trace_run_experiments(csv, 42ULL);
        return 0;
    }

    Cache *active_cache = NULL;
    Trace *active_trace = NULL;

    for (;;) {
        print_menu(active_cache, active_trace);
        int choice = -1;
        ReadStatus rstatus = read_int_prompt("Enter option: ", &choice);
        if (rstatus == READ_EOF) {
            cache_destroy(active_cache);
            trace_destroy(active_trace);
            return 0;
        }
        if (rstatus == READ_EMPTY) {
            printf("Empty input. Please enter a menu number (0-6).\n");
            continue;
        }
        if (rstatus != READ_OK) {
            printf("Invalid input. Please enter a number.\n");
            continue;
        }

        switch (choice) {
            case 1: {
                PolicyType policy;
                if (!select_policy(&policy)) {
                    break;
                }
                int cap = 0;
                if (read_int_prompt("Enter cache capacity N (> 0): ", &cap) != READ_OK || cap <= 0) {
                    printf("Error: cache capacity must be a positive integer (> 0).\n");
                    break;
                }
                Cache *new_cache = cache_create(policy, cap);
                if (!new_cache) {
                    printf("Error: failed to create cache.\n");
                    break;
                }
                cache_destroy(active_cache);
                active_cache = new_cache;
                printf("Created %s cache with capacity %d.\n", active_cache->name, cap);
                break;
            }

            case 2: {
                if (!active_cache) {
                    printf("No active cache. Please create one first (option 1).\n");
                    break;
                }
                int key = 0;
                if (read_int_prompt("Enter integer key to access/insert: ", &key) != READ_OK) {
                    printf("Invalid key.\n");
                    break;
                }
                bool hit = cache_access(active_cache, key);
                printf("Key %d -> %s\n", key, hit ? "HIT" : "MISS (inserted)");
                break;
            }

            case 3: {
                cache_print_state(active_cache);
                break;
            }

            case 4: {
                printf("Select trace type:\n");
                printf("  1. Uniform Random\n");
                printf("  2. Zipf-skewed (alpha=1.0)\n");
                printf("  3. Bursty (shifting popularity)\n");
                printf("  4. Looping (cyclic scan)\n");
                printf("  5. Mixed (50%% Zipf + 50%% cyclic scan)\n");
                int tchoice = 0;
                if (read_int_prompt("Choice [1-5]: ", &tchoice) != READ_OK || tchoice < 1 || tchoice > 5) {
                    printf("Invalid trace type.\n");
                    break;
                }
                int len = 0, univ = 0, loop_len = 50, seed_i = 42;
                if (read_int_prompt("Trace length (e.g., 10000): ", &len) != READ_OK || len <= 0) {
                    printf("Error: trace length must be > 0.\n");
                    break;
                }
                if (read_int_prompt("Key universe size (e.g., 200): ", &univ) != READ_OK || univ <= 0) {
                    printf("Error: universe size must be > 0.\n");
                    break;
                }
                if (tchoice == 4 || tchoice == 5) {
                    if (read_int_prompt("Loop length (e.g., 50): ", &loop_len) != READ_OK || loop_len <= 0) {
                        printf("Error: loop length must be > 0.\n");
                        break;
                    }
                }
                if (read_int_prompt("Random seed (e.g., 42): ", &seed_i) != READ_OK) {
                    printf("Invalid seed, using 42.\n");
                    seed_i = 42;
                }
                Trace *new_trace = trace_generate((TraceType)(tchoice - 1), (size_t)len,
                                                  univ, loop_len, (uint64_t)(unsigned int)seed_i);
                if (!new_trace) {
                    printf("Error generating trace.\n");
                    break;
                }
                trace_destroy(active_trace);
                active_trace = new_trace;
                printf("Generated %s trace of length %zu.\n",
                       trace_type_name(active_trace->type), active_trace->length);
                break;
            }

            case 5: {
                if (!active_trace || active_trace->length == 0) {
                    printf("Active trace is empty or not generated yet (option 4).\n");
                    break;
                }
                int mode = 0;
                printf("1. Run active cache policy\n");
                printf("2. Compare all 4 policies at a given cache size\n");
                if (read_int_prompt("Choice [1-2]: ", &mode) != READ_OK || (mode != 1 && mode != 2)) {
                    printf("Invalid choice.\n");
                    break;
                }
                if (mode == 1) {
                    if (!active_cache) {
                        printf("No active cache. Please create one first (option 1).\n");
                        break;
                    }
                    CacheStats st = trace_run(active_cache, active_trace);
                    printf("%s on %s trace: Hits=%zu, Misses=%zu, Evictions=%zu, Hit Ratio=%.2f%%\n",
                           active_cache->name, trace_type_name(active_trace->type),
                           st.hits, st.misses, st.evictions, st.hit_ratio * 100.0);
                } else {
                    int cap = 0;
                    if (read_int_prompt("Enter cache capacity N (> 0): ", &cap) != READ_OK || cap <= 0) {
                        printf("Error: capacity must be > 0.\n");
                        break;
                    }
                    printf("\nComparison on %s trace (len=%zu, capacity=%d):\n",
                           trace_type_name(active_trace->type), active_trace->length, cap);
                    for (int p = 0; p < 4; p++) {
                        Cache *c = cache_create((PolicyType)p, cap);
                        CacheStats st = trace_run(c, active_trace);
                        printf("  %-10s: Hits=%6zu | Misses=%6zu | Evictions=%6zu | Hit Ratio=%6.2f%%\n",
                               c->name, st.hits, st.misses, st.evictions, st.hit_ratio * 100.0);
                        cache_destroy(c);
                    }
                }
                break;
            }

            case 6: {
                trace_run_experiments("results/experiment_results.csv", 42ULL);
                break;
            }

            case 0: {
                cache_destroy(active_cache);
                trace_destroy(active_trace);
                printf("Goodbye!\n");
                return 0;
            }

            default:
                printf("Invalid menu option.\n");
                break;
        }
    }
}
