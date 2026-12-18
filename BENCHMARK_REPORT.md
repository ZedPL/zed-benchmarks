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

## Post-`#111`–`#122` + `libzed 72f3fbd` Live Core-0 Hardware-PMU Refresh (`zedc 14288c432`, 17 Workloads)

Fresh 5-sample median Core-0 hardware-PMU measurements (`ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1`, `gcc -O3 -march=native -flto -ffp-contract=off -std=c11` vs. `zedc build --dot-assign --strip --no-dwarf --opt release`, recorded in [`results/post_122_pmu_refresh.json`](results/post_122_pmu_refresh.json)) on `zedc 14288c432` + `libzed 72f3fbd`:

- **Core-8 C-Parity**: **`0.748x`** wall geomean (**7/8 beat C11 `-O3`**, `0.744x` cycle geomean; improved from `0.766x`, with `word_freq_hash` narrowing from `1.710x` to **`1.077x`**).
- **ML-3 Suite**: **`1.889x`** wall geomean — a **`44.2x` speedup** over the prior `83.51x` baseline (`ml_jax_vmap_scan` beats C11 `-O3` at **`0.887x`**, `ml_llama_q4_gemv` `96.10x -> 2.564x`, `ml_torch_autograd` `210.26x -> 2.966x`).
- **`lang_suite`-6**: `hurwitz_ad_grad` improved **`7.5x` wall / `10.0x` instructions** (`19.016x -> 2.546x` wall, `219.77x -> 21.97x` insns); `grammar_log_parse` improved `2.692x -> 1.608x`; `closure_pipeline` improved `24.059x -> 15.273x`.
- **Verification**: **17/17** 4-way bit-identical parity PASS, **7/7** Core-0 PMU `1x -> 8x` scaling PASS (all preferred `<= 9.0x`), **2/2** negative controls REJECTED (`quad = 57.33x`, `alloc = 47.86x`), **17/17** stripped ELFs `< 1 MB` (`0` leaked compiler symbols), and **27/27** pure-Zed SVGs pass `svg_overlap_audit.zed` (`failed=0`).
- **Compiler Regression Note (`http_arena`)**: Under `zedc 14288c432`, `benchmarks/http_arena/zed/main.zed` fails the standalone `< 1 MB` ELF budget (`2,220,088 B >= 999,999 B`); `results/http_arena.json` preserves the last passing baseline until codegen size is reduced.

| Benchmark | Group | `bench_n` | C11 `-O3` (ms) | Zed AOT (ms) | Wall Ratio (Zed/C) | Cycle Ratio (Zed/C) | Insn Ratio (Zed/C) | Stripped ELF | Parity |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| `spectral_norm` | Core 8 | `2,000` | `1,086.16` | `808.34` | **`0.744x`** | **`0.716x`** | **`0.767x`** | `556.2 KiB` | 4-way PASS |
| `nbody` | Core 8 | `5,000,000` | `2,097.97` | `1,690.79` | **`0.806x`** | **`0.895x`** | `1.581x` | `605.4 KiB` | 4-way PASS |
| `binary_trees` | Core 8 | `18` | `6,446.53` | `3,246.76` | **`0.504x`** | **`0.431x`** | **`0.661x`** | `555.8 KiB` | 4-way PASS |
| `mandelbrot` | Core 8 | `4,000` | `5,545.50` | `3,180.98` | **`0.574x`** | **`0.626x`** | `1.055x` | `525.2 KiB` | 4-way PASS |
| `fannkuch_redux` | Core 8 | `11` | `18,768.86` | `13,500.62` | **`0.719x`** | **`0.773x`** | **`0.938x`** | `553.3 KiB` | 4-way PASS |
| `word_freq_hash` | Core 8 | `100,000` | `62.90` | `67.74` | `1.077x` | `1.460x` | `1.878x` | `553.3 KiB` | 4-way PASS |
| `json_escape_scan` | Core 8 | `1,000,000` | `1,575.48` | `1,403.96` | **`0.891x`** | **`0.746x`** | `1.758x` | `574.1 KiB` | 4-way PASS |
| `graph_dijkstra` | Core 8 | `100,000` | `137.28` | `112.13` | **`0.817x`** | **`0.644x`** | `1.137x` | `564.9 KiB` | 4-way PASS |
| **Core-8 Geomean** | **7/8 beat C** | — | — | — | **`0.748x`** | **`0.744x`** | `1.146x` | **`561.0 KiB`** mean | **8/8 PASS** |
| `ml_llama_q4_gemv` | ML 3 | `120` | `53.89` | `138.19` | `2.564x` | `2.982x` | `3.067x` | `723.0 KiB` | 4-way PASS |
| `ml_torch_autograd` | ML 3 | `120` | `35.16` | `104.30` | `2.966x` | `3.730x` | `8.000x` | `621.4 KiB` | 4-way PASS |
| `ml_jax_vmap_scan` | ML 3 | `120` | `11.35` | `10.07` | **`0.887x`** | `2.014x` | `6.699x` | `571.0 KiB` | 4-way PASS |
| **ML-3 Geomean** | **44.2x faster** | — | — | — | **`1.889x`** | — | — | **all `< 725 KiB`** | **3/3 PASS** |
| `adt_expr_eval` | Lang Suite 6 | `4,096` | `6.74` | `19.95` | `2.960x` | `7.220x` | `24.776x` | `533.9 KiB` | 4-way PASS |
| `closure_pipeline` | Lang Suite 6 | `16,384` | `11.17` | `170.64` | `15.273x` | `71.559x` | `133.125x` | `541.9 KiB` | 4-way PASS |
| `dbsp_graph_delta` | Lang Suite 6 | `16,384` | `7.92` | `11.04` | `1.395x` | `3.139x` | `8.547x` | `504.9 KiB` | 4-way PASS |
| `exact_bigint_rat` | Lang Suite 6 | `1,024` | `42.06` | `147.98` | `3.518x` | `3.744x` | `5.613x` | `473.4 KiB` | 4-way PASS |
| `grammar_log_parse` | Lang Suite 6 | `4,096` | `9.88` | `15.89` | `1.608x` | `15.299x` | `71.979x` | `564.3 KiB` | 4-way PASS |
| `hurwitz_ad_grad` | Lang Suite 6 | `8,192` | `6.93` | `17.65` | `2.546x` | `5.848x` | `21.969x` | `492.8 KiB` | 4-way PASS |
| **All-17 Geomean** | **17/17 `< 1 MB`** | — | — | — | **`1.457x`** | `2.271x` | `4.490x` | **max `723.0 KiB`** | **17/17 PASS** |

## Post-Wave `#72`–`#82` Live Core-0 Hardware-PMU Refresh (`zedc 286bda3da`)

- **Timestamp (UTC):** `2026-12-18T04:15:44Z`
- **Compiler:** `zedc 286bda3da24abb72be42a358d807b773f736bb86` (`--dot-assign --strip --no-dwarf --opt release`) vs. `gcc -O3 -march=native -flto -ffp-contract=off -std=c11`
- **Harness:** Core-0 pinned (`ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1`), 5-sample median, raw metrics saved in [`results/post_wave82_pmu_refresh.json`](results/post_wave82_pmu_refresh.json)
- **SVG Chart Audit:** **27/27** pure-Zed SVGs in `charts/*.svg` and `docs/charts/*.svg` pass `scripts/charting/svg_overlap_audit.zed` (`failed=0`, light `#FFFFFF` canvas, `>= 12px` typography, zero overlapping labels, zero `.py` charting scripts)

| Benchmark | Group | `bench_n` | Zed Wall (ms) | C11 Wall (ms) | Zed / C Wall | Zed / C Cycles | Zed / C Insns | Zed Stripped ELF | Parity |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| `graph_dijkstra` | Core 8 | `100,000` | `51.37` | `98.96` | **`0.519×`** | **`0.615×`** | **`0.980×`** | `222.2 KiB` (`227,528 B`) | SHA-256 PASS |
| `binary_trees` | Core 8 | `18` | `2,647.79` | `4,807.89` | **`0.551×`** | **`0.536×`** | **`0.741×`** | `207.0 KiB` (`211,984 B`) | 4-way PASS |
| `mandelbrot` | Core 8 | `4,000` | `2,384.43` | `3,960.15` | **`0.602×`** | **`0.626×`** | `1.055×` | `189.0 KiB` (`193,536 B`) | 4-way PASS |
| `spectral_norm` | Core 8 | `2,000` | `624.16` | `873.73` | **`0.714×`** | **`0.715×`** | **`0.767×`** | `213.4 KiB` (`218,512 B`) | 4-way PASS |
| `json_escape_scan` | Core 8 | `1,000,000` | `848.14` | `1,108.23` | **`0.765×`** | **`0.727×`** | `1.733×` | `234.7 KiB` (`240,296 B`) | SHA-256 PASS |
| `fannkuch_redux` | Core 8 | `11` | `8,827.45` | `10,707.20` | **`0.824×`** | **`0.749×`** | **`0.938×`** | `214.7 KiB` (`219,864 B`) | SHA-256 PASS |
| `nbody` | Core 8 | `5,000,000` | `1,192.85` | `1,332.43` | **`0.895×`** | **`0.881×`** | `1.581×` | `266.1 KiB` (`272,488 B`) | 4-way PASS |
| `word_freq_hash` | Core 8 | `500,000` | `160.45` | `93.85` | `1.710×` | `1.580×` | `1.741×` | `213.8 KiB` (`218,960 B`) | SHA-256 PASS |
| **Core-8 Geomean** | **7/8 beat C** | — | — | — | **`0.766×`** (`1.31×` faster) | **`0.760×`** | `1.128×` | **`220.1 KiB`** mean | **8/8 PASS** |
| `codec_packet_roundtrip` | Wave `#72`–`#82` | `10,000` | `109.50` | `130.95` | **`0.836×`** | **`0.763×`** | `4.552×` | `186.6 KiB` (`191,048 B`) | 4-way PASS |
| `hurwitz_quat_rotate` | Wave `#72`–`#82` | `200,000` | `30.32` | `25.62` | `1.184×` | `1.200×` | `1.635×` | `181.4 KiB` (`185,704 B`) | SHA-256 PASS |
| `ad_grad_rosenbrock` | Wave `#72`–`#82` | `4,096` | `21.73` | `11.38` | `1.909×` | `4.387×` | `7.628×` | `216.9 KiB` (`222,072 B`) | 4-way PASS |
| `ump_record_sroa_pipeline` | Wave `#72`–`#82` | `100,000` | `83.36` | `15.61` | `5.340×` | `6.757×` | `5.348×` | `238.0 KiB` (`243,760 B`) | 4-way PASS |
| `ump_interproc_sroa_records` | Wave `#72`–`#82` | `100,000` | `47.40` | `4.81` | `9.847×` | `15.365×` | `19.079×` | `211.2 KiB` (`216,224 B`) | SHA-256 PASS |
| `text_rope_utf8_pipeline` | Wave `#72`–`#82` | `8,192` | `163.83` | `9.13` | `17.944×` | `17.532×` | `14.488×` | `239.3 KiB` (`245,080 B`) | SHA-256 PASS |
| `parallel_shortcircuit_predicates` | Wave `#72`–`#82` | `65,536` | `120.37` | `5.20` | `23.157×` | `54.099×` | `59.025×` | `285.8 KiB` (`292,624 B`) | SHA-256 PASS |
| `grammar_binary_protocol_codec` | Wave `#72`–`#82` | `65,536` | `80.49` | `3.10` | `25.955×` | `71.777×` | `133.233×` | `279.7 KiB` (`286,384 B`) | SHA-256 PASS |
| **All-16 Geomean** | **16/16 `< 300 KB`** | — | — | — | **`2.085×`** | **`2.549×`** | `3.780×` | **max `285.8 KiB`** | **16/16 PASS** |

### Core-0 Hardware-PMU `1x -> 8x` Scaling & Negative Controls

| Workload | `N1 -> N8` | Retired Insns (`1x -> 8x`) | Scaling Ratio | Gate Result |
| --- | --- | ---: | ---: | --- |
| `nbody` | `50,000 -> 400,000` | `32,900,049 -> 261,450,117` | `7.947×` | PASS (`O(N)`) |
| `ump_record_sroa_pipeline` | `10,000 -> 80,000` | `25,318,011 -> 201,208,943` | `7.947×` | PASS (`O(N)`) |
| `ump_interproc_sroa_records` | `10,000 -> 80,000` | `13,964,031 -> 110,214,087` | `7.893×` | PASS (`O(N)`) |
| `ad_grad_rosenbrock` | `512 -> 4,096` | `9,802,755 -> 76,605,954` | `7.815×` | PASS (`O(N)`) |
| `codec_packet_roundtrip` | `1,000 -> 8,000` | `27,973,054 -> 222,211,907` | `7.944×` | PASS (`O(N)`) |
| `json_escape_scan` | `50,000 -> 400,000` | `146,855,727 -> 1,067,075,095` | `7.266×` | PASS (`O(N)`) |
| `neg_controls` (`quad`) | `512 -> 4,096` | `32,240,919 -> 2,047,531,534` | `63.51×` | REJECTED (`> 10.5×`) |
| `neg_controls` (`alloc`) | `512 -> 4,096` | `44,882,036 -> 2,661,333,703` | `59.30×` | REJECTED (`> 10.5×`) |

## Historical 8-Language Baseline (`2026-12-13`, `results/bench_full.json`)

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
