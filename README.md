# CacheSim

A modular, menu-driven C cache replacement simulator implementing **FIFO**, **LRU**, **LFU**, and a bonus **Adaptive (Ghost-Regret LRU/LFU)** policy behind a unified interface, complete with reproducible workload trace generators, unit tests, and plotting scripts.

## Project Structure

- `include/hash_table.h`, `src/hash_table.c` — Open-chaining hash table with Murmur3 integer finalizer and dynamic resizing (load factor $\le 0.75$).
- `include/dll.h`, `src/dll.c` — Doubly linked list with $O(1)$ front insertion, arbitrary-node unlinking, and move-to-front.
- `include/cache.h`, `src/cache.c` — Unified `Cache` policy interface (`cache_create`, `cache_access`, `cache_print_state`, `cache_get_stats`, `cache_reset`, `cache_destroy`).
- `src/fifo.c` — **FIFO**: circular array queue + hash table.
- `src/lru.c` — **LRU**: doubly linked list + hash table.
- `src/lfu.c` — **LFU**: doubly linked list of frequency buckets + hash table; deterministic tie-breaking by recency (LRU within the minimum-frequency bucket).
- `src/adaptive.c` — **Adaptive (Bonus)**: Ghost-Regret adaptive switcher combining an LRU list, LFU frequency buckets, and two bounded ghost queues (`ghost_lru`, `ghost_lfu`) to dynamically shift between recency-biased and frequency-biased eviction.
- `include/trace.h`, `src/trace.c` — Deterministic `SplitMix64` PRNG trace generators (`Uniform`, `Zipf`, `Bursty`, `Looping`, `Mixed`) and 10-seed experiment runner.
- `src/main.c` — Interactive menu-driven CLI (and `--experiment` batch mode).
- `tests/unit_tests.c` — Standalone unit tests for data structures, policies, tie-breaking, and edge cases.
- `scripts/plot_results.py` — Generates hit-ratio vs. cache-size curves from `results/experiment_results.csv`.

## Build & Run

### Compile & Run Unit Tests
```powershell
New-Item -ItemType Directory -Force -Path build, results | Out-Null
gcc -Wall -Wextra -Werror -O2 -Iinclude src/hash_table.c src/dll.c src/cache.c src/fifo.c src/lru.c src/lfu.c src/adaptive.c src/trace.c tests/unit_tests.c -lm -o build/unit_tests.exe
.\build\unit_tests.exe
```

### Compile & Run Interactive Simulator
```powershell
gcc -Wall -Wextra -Werror -O2 -Iinclude src/hash_table.c src/dll.c src/cache.c src/fifo.c src/lru.c src/lfu.c src/adaptive.c src/trace.c src/main.c -lm -o build/cachesim.exe
.\build\cachesim.exe
```

### Run Experiments & Generate Plots
```powershell
.\build\cachesim.exe --experiment results/experiment_results.csv
python scripts/plot_results.py
```

## Time & Space Complexity

All three core policies (and the Adaptive policy) achieve **$O(1)$ average-case time complexity** per `access` (hit, miss/insert, and eviction), under the standard assumption that the hash table maintains $O(1)$ average lookup, insertion, and deletion (enforced here via dynamic resizing at load factor $> 0.75$ and a mixing hash function).

| Policy | Lookup | Hit Update | Miss + Evict | Space | Tie-Breaking / Notes |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **FIFO** | $O(1)$ avg | $O(1)$ | $O(1)$ avg | $O(C)$ | Circular array index advance; no reorder on hit |
| **LRU** | $O(1)$ avg | $O(1)$ | $O(1)$ avg | $O(C)$ | `dll_move_to_front` on hit; `dll_pop_back` on evict |
| **LFU** | $O(1)$ avg | $O(1)$ avg | $O(1)$ avg | $O(C)$ | Ascending `FreqBucket` DLL; evicts tail of `head_bucket` (LRU among min-freq) |
| **Adaptive** | $O(1)$ avg | $O(1)$ avg | $O(1)$ avg | $O(C)$ | Maintains dual LRU/LFU links + two $O(C)$ ghost queues |

## Edge Cases Handled

- **Cache size $\le 0$**: `cache_create(policy, capacity)` returns `NULL` safely; menu rejects non-positive capacities.
- **Miss on uncached key**: Inserts the key (and evicts if at capacity).
- **Duplicate insert/access**: Treated as a cache hit; does not create a second entry.
- **Empty or NULL trace**: `trace_run` resets the cache and returns `0.0` hit ratio safely.
- **Invalid menu input**: `fgets` + `strtol` validation prevents `scanf` infinite loops on non-numeric input.
- **LFU ties**: Deterministic eviction of the least-recently-used key within the minimum-frequency bucket.

## Experiment Summary & Novelty Angle

Experiments are run across **10 seeds** (`42..51`, `len=20000`, `universe=200`, `loop_len=50`) across cache sizes $\{8, 16, 24, 32, 40, 48, 56, 64\}$, reporting **mean ± standard deviation**:

- **Uniform**: All policies scale linearly with $C / U$ ($\approx 4\%$ at $C=8$ to $\approx 32\%$ at $C=64$).
- **Zipf ($\alpha = 1.0$)**: LFU achieves the highest hit ratio (`54.49% ± 1.01%` vs. LRU `41.65% ± 0.47%` at $C=16$), and Adaptive outperforms LRU (`45.60% ± 0.45%` at $C=16$).
- **Bursty (shifting popularity every 1,000 accesses)**: LFU suffers severe cache pollution from stale frequencies (`14.67% ± 0.19%` at $C=24$), whereas LRU reaches `75.22% ± 0.35%` and **Adaptive reaches `82.19% ± 0.34%`** by detecting LFU ghost hits and switching to recency-biased eviction.
- **Looping ($L = 50$)**: All policies hit `0.00%` for $C < 50$ and jump to `99.75%` once $C \ge 50$.
- **Mixed (50% Zipf + 50% cyclic scan, $L = 50$)**: Separates scan-resistant policies from recency/FIFO — at $C=16$, LFU reaches `26.03% ± 0.96%` and Adaptive reaches `20.65% ± 0.87%`, compared to `12.99% ± 0.37%` (LRU) and `11.02% ± 0.32%` (FIFO).

Generated plots (with $\pm 1\sigma$ shaded bands) are saved in `results/`:
- `results/all_workloads.png`
- `results/curve_uniform.png`, `results/curve_zipf.png`, `results/curve_bursty.png`, `results/curve_looping.png`, `results/curve_mixed.png`
