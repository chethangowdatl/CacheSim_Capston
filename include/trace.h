#ifndef TRACE_H
#define TRACE_H

#include "cache.h"
#include <stddef.h>
#include <stdint.h>

typedef enum {
    TRACE_UNIFORM = 0,
    TRACE_ZIPF = 1,
    TRACE_BURSTY = 2,
    TRACE_LOOPING = 3,
    TRACE_MIXED = 4
} TraceType;

typedef struct Trace {
    int *keys;
    size_t length;
    TraceType type;
    uint64_t seed;
} Trace;

/**
 * Generate a reproducible trace of the specified type.
 * Returns NULL if length == 0, universe_size <= 0, or allocation fails.
 */
Trace *trace_generate(TraceType type, size_t length, int universe_size,
                      int loop_len, uint64_t seed);

/**
 * Free a Trace and its key array.
 */
void trace_destroy(Trace *t);

/**
 * Run a cache policy over a trace (resets the cache first).
 * Handles empty or NULL traces gracefully (returns 0.0).
 */
CacheStats trace_run(Cache *c, const Trace *t);

/**
 * Return the human-readable name of a TraceType.
 */
const char *trace_type_name(TraceType type);

/**
 * Run the 10-seed experiment suite across all 5 traces, multiple cache sizes,
 * and all 4 policies. Prints mean +/- std tables to stdout and writes results to csv_path.
 * Returns true on success.
 */
bool trace_run_experiments(const char *csv_path, uint64_t base_seed);

#endif /* TRACE_H */
