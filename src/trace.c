#include "trace.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

/* Deterministic SplitMix64 PRNG for cross-platform reproducibility */
static uint64_t splitmix64_next(uint64_t *state) {
    uint64_t z = (*state += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

static double rng_uniform01(uint64_t *state) {
    return (double)(splitmix64_next(state) >> 11) * (1.0 / 9007199254740992.0);
}

static int rng_int(uint64_t *state, int bound) {
    if (bound <= 1) {
        return 0;
    }
    return (int)(splitmix64_next(state) % (uint64_t)bound);
}

static int binary_search_cdf(const double *cdf, int n, double u) {
    int lo = 0;
    int hi = n - 1;
    while (lo < hi) {
        int mid = lo + (hi - lo) / 2;
        if (cdf[mid] < u) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return lo;
}

static double *build_zipf_cdf(int universe_size, double alpha) {
    double *cdf = malloc((size_t)universe_size * sizeof(double));
    if (!cdf) {
        return NULL;
    }
    double sum = 0.0;
    for (int i = 0; i < universe_size; i++) {
        sum += 1.0 / pow((double)(i + 1), alpha);
        cdf[i] = sum;
    }
    for (int i = 0; i < universe_size; i++) {
        cdf[i] /= sum;
    }
    return cdf;
}

Trace *trace_generate(TraceType type, size_t length, int universe_size,
                      int loop_len, uint64_t seed) {
    if (length == 0 || universe_size <= 0) {
        return NULL;
    }

    Trace *t = malloc(sizeof(Trace));
    if (!t) {
        return NULL;
    }
    t->keys = malloc(length * sizeof(int));
    if (!t->keys) {
        free(t);
        return NULL;
    }

    t->length = length;
    t->type = type;
    t->seed = seed;

    uint64_t rng = seed;

    switch (type) {
        case TRACE_UNIFORM: {
            for (size_t i = 0; i < length; i++) {
                t->keys[i] = rng_int(&rng, universe_size);
            }
            break;
        }

        case TRACE_ZIPF: {
            double *cdf = build_zipf_cdf(universe_size, 1.0);
            if (!cdf) {
                trace_destroy(t);
                return NULL;
            }
            for (size_t i = 0; i < length; i++) {
                double u = rng_uniform01(&rng);
                t->keys[i] = binary_search_cdf(cdf, universe_size, u);
            }
            free(cdf);
            break;
        }

        case TRACE_BURSTY: {
            const size_t phase_len = 1000;
            int hot_size = universe_size / 10;
            if (hot_size < 5) {
                hot_size = (universe_size < 5) ? universe_size : 5;
            }
            for (size_t i = 0; i < length; i++) {
                size_t phase = i / phase_len;
                int hot_start = (int)((phase * (size_t)hot_size) % (size_t)universe_size);
                double p = rng_uniform01(&rng);
                if (p < 0.85) {
                    t->keys[i] = (hot_start + rng_int(&rng, hot_size)) % universe_size;
                } else {
                    t->keys[i] = rng_int(&rng, universe_size);
                }
            }
            break;
        }

        case TRACE_LOOPING: {
            int effective_loop = (loop_len > 0) ? loop_len : 50;
            for (size_t i = 0; i < length; i++) {
                t->keys[i] = (int)(i % (size_t)effective_loop);
            }
            break;
        }

        case TRACE_MIXED: {
            /* 50% Zipf hot keys + 50% cyclic scan shifted above universe_size to test scan resistance */
            int effective_loop = (loop_len > 0) ? loop_len : 50;
            double *cdf = build_zipf_cdf(universe_size, 1.0);
            if (!cdf) {
                trace_destroy(t);
                return NULL;
            }
            size_t scan_idx = 0;
            for (size_t i = 0; i < length; i++) {
                if (rng_uniform01(&rng) < 0.50) {
                    double u = rng_uniform01(&rng);
                    t->keys[i] = binary_search_cdf(cdf, universe_size, u);
                } else {
                    t->keys[i] = universe_size + (int)(scan_idx % (size_t)effective_loop);
                    scan_idx++;
                }
            }
            free(cdf);
            break;
        }

        default:
            trace_destroy(t);
            return NULL;
    }

    return t;
}

void trace_destroy(Trace *t) {
    if (!t) {
        return;
    }
    free(t->keys);
    free(t);
}

CacheStats trace_run(Cache *c, const Trace *t) {
    CacheStats empty = {0, 0, 0, 0, 0.0};
    if (!c) {
        return empty;
    }
    cache_reset(c);
    if (!t || !t->keys || t->length == 0) {
        return cache_get_stats(c);
    }
    for (size_t i = 0; i < t->length; i++) {
        cache_access(c, t->keys[i]);
    }
    return cache_get_stats(c);
}

const char *trace_type_name(TraceType type) {
    switch (type) {
        case TRACE_UNIFORM: return "Uniform";
        case TRACE_ZIPF:    return "Zipf";
        case TRACE_BURSTY:  return "Bursty";
        case TRACE_LOOPING: return "Looping";
        case TRACE_MIXED:   return "Mixed";
        default:            return "Unknown";
    }
}

bool trace_run_experiments(const char *csv_path, uint64_t base_seed) {
    const int cache_sizes[] = {8, 16, 24, 32, 40, 48, 56, 64};
    const size_t num_sizes = sizeof(cache_sizes) / sizeof(cache_sizes[0]);
    const TraceType traces[] = {TRACE_UNIFORM, TRACE_ZIPF, TRACE_BURSTY, TRACE_LOOPING, TRACE_MIXED};
    const size_t num_traces = sizeof(traces) / sizeof(traces[0]);
    const PolicyType policies[] = {POLICY_FIFO, POLICY_LRU, POLICY_LFU, POLICY_ADAPTIVE};
    const size_t num_policies = sizeof(policies) / sizeof(policies[0]);

    const size_t num_seeds = 10;
    const size_t trace_len = 20000;
    const int universe_size = 200;
    const int loop_len = 50;

    FILE *fp = NULL;
    if (csv_path) {
        fp = fopen(csv_path, "w");
        if (fp) {
            fprintf(fp, "trace,cache_size,policy,mean_hit_ratio,std_hit_ratio,num_seeds\n");
        } else {
            printf("Warning: could not open '%s' for writing.\n", csv_path);
        }
    }

    for (size_t ti = 0; ti < num_traces; ti++) {
        TraceType tt = traces[ti];

        if (tt == TRACE_LOOPING || tt == TRACE_MIXED) {
            printf("\n=== Trace: %s (len=%zu, universe=%d, loop_len=%d, seeds=%llu..%llu) ===\n",
                   trace_type_name(tt), trace_len, universe_size, loop_len,
                   (unsigned long long)base_seed,
                   (unsigned long long)(base_seed + num_seeds - 1));
        } else {
            printf("\n=== Trace: %s (len=%zu, universe=%d, seeds=%llu..%llu) ===\n",
                   trace_type_name(tt), trace_len, universe_size,
                   (unsigned long long)base_seed,
                   (unsigned long long)(base_seed + num_seeds - 1));
        }

        printf("%-9s | %-15s | %-15s | %-15s | %-15s\n",
               "CacheSize", "FIFO", "LRU", "LFU", "Adaptive");
        printf("----------+-----------------+-----------------+-----------------+-----------------\n");

        /* Store [size_idx][policy_idx][seed_idx] */
        double results[8][4][10];

        for (size_t k = 0; k < num_seeds; k++) {
            Trace *t = trace_generate(tt, trace_len, universe_size, loop_len, base_seed + k);
            if (!t) {
                printf("Error generating trace %s\n", trace_type_name(tt));
                if (fp) fclose(fp);
                return false;
            }
            for (size_t si = 0; si < num_sizes; si++) {
                int cap = cache_sizes[si];
                for (size_t pi = 0; pi < num_policies; pi++) {
                    Cache *c = cache_create(policies[pi], cap);
                    CacheStats st = trace_run(c, t);
                    results[si][pi][k] = st.hit_ratio;
                    cache_destroy(c);
                }
            }
            trace_destroy(t);
        }

        for (size_t si = 0; si < num_sizes; si++) {
            int cap = cache_sizes[si];
            double means[4] = {0.0, 0.0, 0.0, 0.0};
            double stds[4] = {0.0, 0.0, 0.0, 0.0};

            for (size_t pi = 0; pi < num_policies; pi++) {
                double sum = 0.0;
                for (size_t k = 0; k < num_seeds; k++) {
                    sum += results[si][pi][k];
                }
                double mean = sum / (double)num_seeds;
                double sq_diff = 0.0;
                for (size_t k = 0; k < num_seeds; k++) {
                    double d = results[si][pi][k] - mean;
                    sq_diff += d * d;
                }
                double std = (num_seeds > 1) ? sqrt(sq_diff / (double)(num_seeds - 1)) : 0.0;
                means[pi] = mean;
                stds[pi] = std;

                if (fp) {
                    fprintf(fp, "%s,%d,%s,%.6f,%.6f,%zu\n",
                            trace_type_name(tt), cap, policy_type_name(policies[pi]),
                            mean, std, num_seeds);
                }
            }

            printf("%-9d | %5.2f%% +/- %4.2f | %5.2f%% +/- %4.2f | %5.2f%% +/- %4.2f | %5.2f%% +/- %4.2f\n",
                   cap,
                   means[0] * 100.0, stds[0] * 100.0,
                   means[1] * 100.0, stds[1] * 100.0,
                   means[2] * 100.0, stds[2] * 100.0,
                   means[3] * 100.0, stds[3] * 100.0);
        }
    }

    if (fp) {
        fclose(fp);
        printf("\nResults exported to %s\n", csv_path);
    }
    return true;
}
