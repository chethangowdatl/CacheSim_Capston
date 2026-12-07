# AI Usage Log

This file documents AI assistance used during the development, debugging, and verification of **CacheSim**, in accordance with course deliverables.

## Session 1: Initial Architecture & Core Policies
- **Prompt / Goal**: Design and implement a menu-driven C cache simulator (`FIFO`, `LRU`, `LFU`, and bonus `Adaptive`) behind a unified `Cache` interface, with `O(1)` average complexity, reproducible trace generators (`Uniform`, `Zipf`, `Bursty`, `Looping`), unit tests, and matplotlib plotting.
- **Outputs**:
  - `include/hash_table.h`, `src/hash_table.c`, `include/dll.h`, `src/dll.c`
  - `include/cache.h`, `src/cache.c`, `src/fifo.c`, `src/lru.c`, `src/lfu.c`, `src/adaptive.c`
  - `include/trace.h`, `src/trace.c`, `src/main.c`, `tests/unit_tests.c`, `scripts/plot_results.py`, `README.md`
- **Verification**: Compiled with `gcc -Wall -Wextra -Werror -O2` and verified all 7 unit test suites and interactive menu edge cases.

## Session 2: Code Review Fixes, Ghost-List Debugging & 10-Seed Study
- **Prompt / Goal**:
  1. Initialize Git repository with `.gitignore` excluding `build/` and `*.exe`, remove stray `include/cache.exe`, and create `AI_LOG.md`.
  2. Fix two bugs in `src/adaptive.c` ghost-list logic:
     - **Bug 1**: Remove re-entering keys from both `ghost_lru` and `ghost_lfu` on the miss path so a key evicted later by the other policy is not misattributed.
     - **Bug 2**: Replace ring-buffer `GhostQueue` with a recency-ordered `DoublyLinkedList` + `HashTable` so `ghost_push` refreshes existing entries to MRU.
  3. Expand experiments to a **10-seed study** (seeds `42..51`) reporting `mean +/- std`, add a **Mixed (Scan + Hot)** workload (`TRACE_MIXED`) to separate scan-resistant policies (`LFU`, `Adaptive`) from `FIFO`/`LRU`, and apply cosmetic CLI fixes (`loop_len` only shown for `Looping`/`Mixed`, clean blank-input handling).
  4. Strengthen `tests/unit_tests.c` with hand-computed traces (`{1,2,3,1}` and `{1,1,2,3,1}`), capacity/hit/eviction invariants over 2,000 accesses, and edge-case checks.
- **Verification**:
  - Compiled with `-Wall -Wextra -Werror -Wshadow -O2` and passed all 7 unit test suites.
  - Ran 10-seed experiment suite: confirmed `Adaptive` on `Bursty` is now monotonically increasing (`30.04%` at $C=8$ up to `88.01%` at $C=64$) and `Mixed` clearly separates `LFU` (`26.03%` at $C=16$) and `Adaptive` (`20.65%`) from `LRU` (`12.99%`) and `FIFO` (`11.02%`).
  - Regenerated plots with `±1 std` shaded bands via `scripts/plot_results.py`.

## Session 3: Animated Capstone Presentation
- **Prompt / Goal**: Prepare an animated PowerPoint deck (`CacheSim_Presentation.pptx`) presenting the capstone project by Chethan Gowda T L.
- **Outputs**:
  - `scripts/create_presentation.py` — Generates an 8-slide widescreen deck with OOXML slide transitions (`fade`, `push`, `wipe`) and staggered per-element entrance animations (`fade`, `fly-in`, `zoom`), embedding the 10-seed workload graphs from `results/`.
  - `CacheSim_Presentation.pptx` — Final 8-slide animated presentation.
