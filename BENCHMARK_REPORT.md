# zed-benchmarks Report (`mode=bench`)

- **Timestamp (UTC):** `2026-12-13T14:00:31.537436+00:00`
- **Host:** `Linux-7.3.6-300.fc45.x86_64-x86_64-with-glibc2.44` (`x86_64`, `32` CPUs)
- **Samples:** `5` cold, `2` warm-JIT iters
- **Pinned cores:** `0`

## Toolchains

| Language | Version |
| --- | --- |
| `c` | `gcc (GCC) 16.2.1 20261029 (Red Hat 16.2.1-3)` |
| `cpp` | `g++ (GCC) 16.2.1 20261029 (Red Hat 16.2.1-3)` |
| `rust` | `rustc 1.102.0-nightly (59cbdee2e 2026-11-17)` |
| `go` | `go version go1.27.4-X:nodwarf5 linux/amd64` |
| `java` | `java version "27.0.1.1" 2026-11-17` |
| `julia` | `julia version 1.13.3` |
| `python` | `Python 3.15.2` |
| `zed` | `zedc 0.1.0` |

## Summary Comparison (Zed vs. GCC -O3 C)

| Benchmark | Zed Wall (Median) | C Wall (Median) | Zed / C Wall | Python / Zed Speedup | Zed / C Insns | Peak RSS (Zed vs C) | Zed Stripped ELF |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `nbody` | 497.76 ms | 236.45 ms | **2.11×** | — | 1.92× | 2,064 KiB (2,132 C) | 607.7 KiB (622,240 B) |
| `spectral_norm` | 170.70 ms | 113.81 ms | **1.50×** | — | 2.60× | 1,944 KiB (2,232 C) | 632.3 KiB (647,520 B) |
| `binary_trees` | 7293.54 ms | 1364.90 ms | **5.34×** | — | 3.65× | 34,764 KiB (34,908 C) | 575.4 KiB (589,256 B) |
| `mandelbrot` | 845.13 ms | 839.57 ms | **1.01×** | — | 2.11× | 2,208 KiB (2,232 C) | 593.3 KiB (607,552 B) |
| `fannkuch_redux` | 2357.83 ms | 2535.02 ms | **0.93×** | — | 1.04× | 2,068 KiB (2,280 C) | 693.4 KiB (710,016 B) |
| `word_freq_hash` | 156.13 ms | 30.53 ms | **5.11×** | — | 5.64× | 10,416 KiB (6,556 C) | 675.7 KiB (691,928 B) |
| `json_escape_scan` | 338.30 ms | 271.04 ms | **1.25×** | — | 2.16× | 2,440 KiB (2,640 C) | 683.0 KiB (699,352 B) |
| `graph_dijkstra` | 76.89 ms | 31.70 ms | **2.43×** | — | 5.52× | 6,828 KiB (7,056 C) | 644.6 KiB (660,064 B) |
| `levenshtein_dp` | 367.56 ms | 70.62 ms | **5.20×** | — | 6.12× | 2,192 KiB (2,208 C) | 596.5 KiB (610,800 B) |
| **Geometric mean** | — | — | **2.21×** | — | **2.94×** | — | **633.5 KiB** (mean) |

### Cross-Language Overview Charts (`libzed.charting` SVG)

![Cross-language overview relative to GCC -O3 C](charts/overview_vs_c.svg)

![Overall geometric mean across all benchmarks relative to GCC -O3 C](charts/geomean_summary.svg)

![Standalone stripped native binary sizes](charts/binary_size.svg)

![Zed 1-to-16 physical-core scalability](charts/scaling_1to16.svg)

![Zed 1-to-16 core speedup curves](charts/multicore_speedup_curves.svg)

![Zed 1-to-16 core parallel efficiency and PMU overhead](charts/multicore_efficiency_pmu.svg)

### Pure-Zed ML Suite Charts (`libzed.charting` SVG)

![Pure-Zed ML benchmarks vs GCC -O3 C](docs/charts/ml_vs_c_bar.svg)

![Pure-Zed ML 1..N-core thread scaling](docs/charts/ml_scaling.svg)

![ml_llama_q4_gemv Zed AOT vs GCC -O3 C](charts/ml_llama_q4_gemv.svg)

![ml_torch_autograd Zed AOT vs GCC -O3 C](charts/ml_torch_autograd.svg)

![ml_jax_vmap_scan Zed AOT vs GCC -O3 C](charts/ml_jax_vmap_scan.svg)

### HttpArena Multi-Protocol Charts (`libzed.charting` SVG)

![HttpArena throughput and relative performance vs C](charts/http_arena_throughput.svg)

![HttpArena latency and hardware-PMU instructions per request](charts/http_arena_latency_pmu.svg)

![HttpArena multi-protocol breakdown, 1-to-16 core scaling, ELF size and RSS](charts/http_arena_protocols.svg)

## `nbody` (`N = 5,000,000`, domain `numeric-fp64`)

- **Verified stdout SHA-256:** `a209785651d3f855b56ffcac6bce1eda49dff67124f34418aedd4ddb91c384c8`

![nbody comparison](charts/nbody.svg)

| Language | Cold Wall (Median) | Warm JIT | Retired Instructions | Cycles | Cache Misses | Peak RSS | Stripped ELF |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `zed` | 497.76 ms (IQR 50.60) | — | 3,785,625,708 | 1,733,906,158 | 8,930 | 2,064 KiB | 607.7 KiB (622,240 B) |
| `c` | 236.45 ms (IQR 3.06) | — | 1,975,171,383 | 1,146,881,611 | 5,449 | 2,132 KiB | 10.6 KiB (10,896 B) |

## `spectral_norm` (`N = 2,000`, domain `linear-algebra-cache`)

- **Verified stdout SHA-256:** `a1c719a1eb113f34314469d275635aa2dbdc6aa02020cd8a6aa4503813e8528f`

![spectral_norm comparison](charts/spectral_norm.svg)

| Language | Cold Wall (Median) | Warm JIT | Retired Instructions | Cycles | Cache Misses | Peak RSS | Stripped ELF |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `zed` | 170.70 ms (IQR 2.09) | — | 1,653,041,707 | 726,294,639 | 34,387 | 1,944 KiB | 632.3 KiB (647,520 B) |
| `c` | 113.81 ms (IQR 3.54) | — | 636,425,185 | 487,467,697 | 149,377 | 2,232 KiB | 14.7 KiB (15,064 B) |

## `binary_trees` (`N = 18`, domain `memory-allocation-trees`)

- **Verified stdout SHA-256:** `a30935fe7dfa41e5b51d1774c123b9a242a0dea7c96291c41f8539d5c3d03b75`

![binary_trees comparison](charts/binary_trees.svg)

| Language | Cold Wall (Median) | Warm JIT | Retired Instructions | Cycles | Cache Misses | Peak RSS | Stripped ELF |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `zed` | 7293.54 ms (IQR 2694.52) | — | 79,002,801,438 | 42,100,170,544 | 30,499,309 | 34,764 KiB | 575.4 KiB (589,256 B) |
| `c` | 1364.90 ms (IQR 753.71) | — | 21,657,998,647 | 6,819,919,127 | 2,425,377 | 34,908 KiB | 14.7 KiB (15,016 B) |

## `mandelbrot` (`N = 4,000`, domain `branching-simd-bitpack`)

- **Verified stdout SHA-256:** `5038cb36cec9240c2454532489da01eb626a2979d02faf4e53eaf841a2ac5ee0`

![mandelbrot comparison](charts/mandelbrot.svg)

| Language | Cold Wall (Median) | Warm JIT | Retired Instructions | Cycles | Cache Misses | Peak RSS | Stripped ELF |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `zed` | 845.13 ms (IQR 11.34) | — | 10,609,468,906 | 2,877,428,090 | 117,595 | 2,208 KiB | 593.3 KiB (607,552 B) |
| `c` | 839.57 ms (IQR 11.81) | — | 5,033,169,568 | 3,640,783,487 | 32,866 | 2,232 KiB | 10.7 KiB (10,936 B) |

## `fannkuch_redux` (`N = 11`, domain `combinatorics-branching`)

- **Verified stdout SHA-256:** `496853c07b61c35473bd742f66bbcf51dc054288614ab62f1529fc07703ebdb5`

![fannkuch_redux comparison](charts/fannkuch_redux.svg)

| Language | Cold Wall (Median) | Warm JIT | Retired Instructions | Cycles | Cache Misses | Peak RSS | Stripped ELF |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `zed` | 2357.83 ms (IQR 92.57) | — | 15,318,419,107 | 10,017,590,639 | 28,891 | 2,068 KiB | 693.4 KiB (710,016 B) |
| `c` | 2535.02 ms (IQR 19.16) | — | 14,686,599,411 | 10,657,580,899 | 5,139 | 2,280 KiB | 10.7 KiB (10,912 B) |

## `word_freq_hash` (`N = 500,000`, domain `hashing-text-sort`)

- **Verified stdout SHA-256:** `7d0551b0a0862e749f47429a292403d0c1c7be2d0b0730cce8367113a4c2cbe4`

![word_freq_hash comparison](charts/word_freq_hash.svg)

| Language | Cold Wall (Median) | Warm JIT | Retired Instructions | Cycles | Cache Misses | Peak RSS | Stripped ELF |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `zed` | 156.13 ms (IQR 0.94) | — | 1,156,272,661 | 617,925,008 | 1,221,564 | 10,416 KiB | 675.7 KiB (691,928 B) |
| `c` | 30.53 ms (IQR 1.61) | — | 205,149,516 | 102,442,917 | 61,374 | 6,556 KiB | 10.7 KiB (10,960 B) |

## `json_escape_scan` (`N = 1,000,000`, domain `parsing-switch-lut`)

- **Verified stdout SHA-256:** `acb35f3cd1cd6e32546909f2af5056390deedc619b47e7f62e16aad847436f6b`

![json_escape_scan comparison](charts/json_escape_scan.svg)

| Language | Cold Wall (Median) | Warm JIT | Retired Instructions | Cycles | Cache Misses | Peak RSS | Stripped ELF |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `zed` | 338.30 ms (IQR 3.31) | — | 3,248,558,685 | 1,424,512,822 | 92,345 | 2,440 KiB | 683.0 KiB (699,352 B) |
| `c` | 271.04 ms (IQR 2.23) | — | 1,501,257,322 | 1,152,462,854 | 1,521,505 | 2,640 KiB | 10.7 KiB (10,960 B) |

## `graph_dijkstra` (`N = 100,000`, domain `graphs-priority-queue`)

- **Verified stdout SHA-256:** `1422c30aaa34ec6f65658e56e812164f9445a1ec4b665118c2b725b9d26466a4`

![graph_dijkstra comparison](charts/graph_dijkstra.svg)

| Language | Cold Wall (Median) | Warm JIT | Retired Instructions | Cycles | Cache Misses | Peak RSS | Stripped ELF |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `zed` | 76.89 ms (IQR 5.60) | — | 382,069,632 | 295,498,653 | 717,862 | 6,828 KiB | 644.6 KiB (660,064 B) |
| `c` | 31.70 ms (IQR 0.58) | — | 69,230,174 | 108,787,711 | 931,291 | 7,056 KiB | 10.7 KiB (10,968 B) |

## `levenshtein_dp` (`N = 8,000`, domain `wavefront-dynamic-programming`)

- **Verified stdout SHA-256:** `db8063137104aaf832d3922acfe299ded6471635c37ffe2472f77c60999bfcb1`

| Language | Cold Wall (Median) | Warm JIT | Retired Instructions | Cycles | Cache Misses | Peak RSS | Stripped ELF |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `zed` | 367.56 ms (IQR 2.26) | — | 4,408,644,616 | 1,547,436,173 | 1,026,520 | 2,192 KiB | 596.5 KiB (610,800 B) |
| `c` | 70.62 ms (IQR 0.51) | — | 720,569,325 | 288,769,194 | 8,138 | 2,208 KiB | 10.7 KiB (10,952 B) |

## Unified Memory Plan (UMP) Benchmark Suite (14 Benchmarks — BEFORE-UMP Baseline)

- **Core-0 Baseline:** `14` benchmarks vs. idiomatic `gcc -O3 -march=native -flto -ffp-contract=off -std=c11`, `5` samples on Core 0 (`zedc` `0e6e61432`), 100% bit-identical SHA-256 parity.
- **Headline Headroom:** Geomean Zed/C = **2.468×**, total BEFORE-UMP heap headroom = **102.48 MB** (`107,463,024 B`) targeted for `0 B` elision by UMP-1B..UMP-5, max stripped AOT ELF = **264.7 KB** (`< 1 MB` ceiling, `0` compiler symbols).

![UMP 14 benchmarks BEFORE-UMP Zed vs GCC -O3 C11](charts/ump_vs_c.svg)

![UMP heap allocation headroom targeted for 0 B elision](charts/ump_heap_headroom.svg)

![UMP stripped standalone AOT ELF sizes vs 1 MB ceiling](charts/ump_elf_sizes.svg)

| Benchmark | UMP Pillar | `bench_n` | C Median (ms) | Zed BEFORE-UMP (ms) | Zed / C | Zed Heap Headroom | `1x->8x` Work / Bytes | Stripped ELF (C / Zed) |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `ump_map_injective_fold` | Law M1 | 16,384 | 11.984 | 28.422 | **2.37×** | 2,905,144 B | 8.44× / 7.99× | 14,512 B / 213,152 B |
| `ump_map_point_query` | Law M2a | 16,384 | 8.079 | 4.868 | **0.60×** | 163,864 B | 3.97× / 1.00× | 14,512 B / 207,464 B |
| `ump_map_homomorphic_hist` | Law M2b | 16,384 | 8.722 | 4.509 | **0.52×** | 45,784 B | 5.79× / 1.00× | 14,512 B / 208,192 B |
| `ump_set_idempotent_reduce` | Law M3 | 16,384 | 7.114 | 22.131 | **3.11×** | 1,212,712 B | 3.35× / 2.00× | 14,512 B / 216,616 B |
| `ump_sm_rle_early_exit` | Law M4 | 16,384 | 9.081 | 15.130 | **1.67×** | 524,720 B | 7.92× / 7.96× | 14,512 B / 210,832 B |
| `ump_unique_cow_poly` | UMP-1B + UMP-2 | 16,384 | 7.874 | 11.938 | **1.52×** | 525,488 B | 7.79× / 7.88× | 14,528 B / 220,424 B |
| `ump_interproc_sroa_records` | UMP-3A | 100,000 | 12.245 | 33.993 | **2.78×** | 24,000,120 B | 8.00× / 8.00× | 14,488 B / 196,656 B |
| `ump_region_arena_wave` | UMP-3B | 16,384 | 5.878 | 37.430 | **6.37×** | 7,602,176 B | 8.00× / 8.00× | 14,512 B / 218,712 B |
| `ump_map_pipeline_m2c` | Law M2c | 16,384 | 16.640 | 46.018 | **2.77×** | 4,671,600 B | 8.55× / 7.97× | 14,512 B / 215,696 B |
| `ump_closure_ho_stream` | FrameCallable | 16,384 | 9.529 | 17.023 | **1.79×** | 262,896 B | 7.96× / 7.86× | 14,512 B / 215,272 B |
| `ump_record_tree_reuse` | Perceus TryReuse | 16,384 | 24.337 | 94.590 | **3.89×** | 36,573,112 B | 7.99× / 7.99× | 22,704 B / 193,672 B |
| `ump_utf8_bytes_pipeline` | Bytes Pipeline | 16,384 | 5.695 | 28.990 | **5.09×** | 2,210,472 B | 8.27× / 7.91× | 14,512 B / 250,944 B |
| `ump_quant_shortcircuit` | Wave Q1/Q2/Q3 | 16,384 | 6.421 | 61.122 | **9.52×** | 12,364,936 B | 7.94× / 8.00× | 14,512 B / 271,032 B |
| `ump_record_sroa_pipeline` | UMP-3A + UMP-1B | 100,000 | 12.679 | 41.231 | **3.25×** | 14,400,000 B | 8.00× / 8.00× | 14,512 B / 195,896 B |
| **Summary / Geomean** | **14 UMP Pillars** | — | — | — | **2.468×** | **107,463,024 B** | **All <= 8.55×** | **Max 271,032 B** |
