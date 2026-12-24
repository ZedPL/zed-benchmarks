# zed-benchmarks

Standalone cross-language benchmark suite for the **Zed** programming language ([zedpl.org](https://zedpl.org/) · [`ZedPL/zedc`](https://github.com/ZedPL/zedc) · [`ZedPL/libzed`](https://github.com/ZedPL/libzed) · [@ZedLang](https://x.com/ZedLang)), comparing single-threaded performance, memory footprint, executable size, and hardware performance counters across **C, C++, Rust, Go, Java, Julia, Python, and Zed** standalone AOT executables, plus **1..16-core hardware-PMU scalability** for Zed.

- **ZedPL Toolchain (`zedpl`):** Benchmarks compile, type-check, and format with **`zedc`** (AOT compiler, `zedc check --deny-warnings --dot-assign`, `zedc fmt --check`), alongside the companion **`zedi`** interpreter/JIT script runner/REPL and **`zedsh`** scripting shell from [`ZedPL/zedc` Releases](https://github.com/ZedPL/zedc/releases).
- **Packages & Manifests:** Multi-unit benchmark suites and runner scripts declare least-privilege capabilities in `zed.manifest` package manifests and import pure-Zed standard-library packages (such as `libzed.charting`) from [`ZedPL/libzed`](https://github.com/ZedPL/libzed) via `ZED_LIBZED_DIR`.

## Cross-Language Visual Summary (Pure-Zed `libzed.charting`)

![Overall geometric mean across all benchmarks relative to GCC -O3 C](charts/geomean_summary.svg)

![Cross-language overview relative to GCC -O3 C](charts/overview_vs_c.svg)

![Zed 1-to-16 physical-core scalability](charts/scaling_1to16.svg)

![Zed 1-to-16 core speedup curves with geometric mean and ideal linear reference](charts/multicore_speedup_curves.svg)

![Zed 1-to-16 core parallel efficiency and hardware-PMU retired-instruction overhead](charts/multicore_efficiency_pmu.svg)

![Standalone stripped native executable sizes](charts/binary_size.svg)

Full per-benchmark 3-panel SVG charts (Wall Time, Retired Instructions, and Peak RSS across all 8 languages, rendered in pure Zed via `libzed.charting`) and raw tables live in **[`BENCHMARK_REPORT.md`](BENCHMARK_REPORT.md)** and the static visual gallery in **[`docs/index.html`](docs/index.html)**, and are regenerated automatically in pure Zed (`libzed.charting`, zero `.py` charting scripts) on every `scripts/run_bench.zed`, `scripts/run_scaling_1to16.zed`, `scripts/run_multicore_scaling.zed`, or `make charts` / `scripts/run_all.sh` run. All **27/27** SVGs in `charts/*.svg` and `docs/charts/*.svg` are rendered in pure Zed (100% pure Zed, zero Python) with a colorblind-safe Okabe-Ito publication palette, subtle `#E5E7EB` gridlines, legible typography hierarchy (`19px` bold titles, `13–13.5px` legends & axis labels, `12px` tick floor, `tabular-nums`), and deterministic uniform-width rounded legend pills, passing the fail-closed pure-Zed SVG layout auditor (`scripts/charting/svg_overlap_audit.zed`: light `#FFFFFF` canvas, `>= 12px` typography, uniform pill widths, zero `0.00 ms` placeholders, and zero overlapping `<text>` bounding boxes).

## HttpArena Multi-Protocol Web Stack Suite (Pure-Zed `libzed.charting`)

In addition to the 9×8 compute kernels, `benchmarks/http_arena/` benchmarks the complete **pure-Zed multi-protocol network stack** (HTTP/1.1 plaintext/JSON/routing+404/pipelining/chunked/multipart/gzip/static-ETag/DB-queries/DB-updates, HTTP/2 + HPACK, HTTP/3 + QPACK over QUIC 1-RTT, gRPC + Protobuf over HTTP/2, and RFC 6455 WebSocket upgrade + room broadcast, plus capability-gated live loopback TCP serving) against idiomatic **C11 (`gcc -O3 -flto`)** and **safe Rust (`rustc -O3 -C lto`)** with 45/45 verified byte-for-byte FNV-1a response parity (15 categories × 3 languages). Full tables, hardware-PMU `1x → 8x` & `1..16` core scaling results, `< 1 MB` stripped ELF audits, and root-cause analysis live in **[`HTTP_ARENA_REPORT.md`](HTTP_ARENA_REPORT.md)**.

![HttpArena Throughput & Relative Performance vs C](charts/http_arena_throughput.svg)

![HttpArena Latency & Hardware-PMU Instructions per Request](charts/http_arena_latency_pmu.svg)

![HttpArena Multi-Protocol Breakdown, 1-to-16 Core Scaling, ELF Size & Peak RSS](charts/http_arena_protocols.svg)

## Core Benchmark Selection (9 Workloads × 8 Languages)

| Benchmark | Domain | `smoke_n` | `bench_n` | Primary Workload Characteristics |
| --- | --- | ---: | ---: | --- |
| `nbody` | Numeric (IEEE-754 `f64`) | `50,000` | `5,000,000` | Tight floating-point loops, `sqrt`, register pressure |
| `spectral_norm` | Linear algebra & cache | `200` | `2,000` | Dense matrix-vector loops, auto-vectorization, cache locality |
| `binary_trees` | Memory allocation & trees | `12` | `18` | Heap allocation, recursive traversal, RC/GC/manual deallocation |
| `mandelbrot` | Branching, SIMD & bit-packing | `400` | `4,000` | Escape-time branching, `f64` arithmetic, MSB bit-packing + FNV-1a |
| `fannkuch_redux` | Combinatorics & branching | `9` | `11` | Small-array permutation generation, prefix reversals, branch prediction |
| `word_freq_hash` | Text & hash tables | `50,000` | `500,000` | Deterministic Zipf ASCII corpus, lowercasing, hash counting, top-K sort |
| `json_escape_scan` | Parsing & switch/LUT dispatch | `50,000` | `1,000,000` | JSON state machine, 256-byte escape classification, integer field parsing |
| `graph_dijkstra` | Graphs & priority queues | `5,000` | `100,000` | Sparse CSR directed graphs (`E = 4V`), binary min-heap Dijkstra |
| `levenshtein_dp` | Wavefront dynamic programming | `1,000` | `8,000` | Unit-cost edit-distance 2D recurrence (`m = N`, `n = N - N/4`, `4.8e7` cells), `O(min(m, n))` row reuse, row/column checksums |

## Ben Dicken (`bddicken/languages`) Cross-Language Benchmarks (4 Workloads × 8 Languages)

All four canonical [`bddicken/languages`](https://github.com/bddicken/languages) benchmarks are implemented idiomatically across **C, C++, Rust, Go, Java, Julia, Python, and Zed** with bit-identical SHA-256 stdout parity and single-row `O(min(m, n))` Wagner–Fischer parity on `bddicken_levenshtein`:

| Benchmark | Domain | `smoke_n` | `bench_n` | Primary Workload Characteristics |
| --- | --- | ---: | ---: | --- |
| `bddicken_hello_world` | Startup & syscall latency | `1` | `1` | Cold process startup, `"Hello, World!\n"` stdout write, and exit latency |
| `bddicken_fibonacci` | Naive recursive DP | `30` | `37` | Textbook naive recursive `fibonacci(N)` (`24,157,817` at `N = 37`) without manual memoization |
| `bddicken_loops` | Nested integer loops | `17` | `40` | `10,000 × 10,000` nested loop (`a[i] += j % u; a[i] += r; return a[r]`, `201,027` at `u = 40`) |
| `bddicken_levenshtein` | All-pairs Wagner–Fischer | `25` | `72` | Unordered all-pairs `O(min(m, n))` Levenshtein distance over the 72-word `levenshtein-words.txt` corpus (`554,324`) |

### Refreshed Core-0 Hardware-PMU Shootout (11 Core & `bddicken_*` Workloads — Zed AOT vs. GCC C11 `-O3`)

Interleaved Core-0 hardware-PMU measurements (`ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1`, `gcc -O3 -march=native -flto -ffp-contract=off -std=c11` vs. `zedc build --dot-assign --strip --no-dwarf --opt release`) with 11/11 4-way bit-identical SHA-256 parity (`JIT --opt off == AOT --opt off == AOT --opt release == C11 -O3`) and `< 1 MB` stripped standalone ELFs (`0` RPATHs, `0` compiler symbols):

| Benchmark | `bench_n` | C11 `-O3` (ms) | Zed AOT (ms) | Wall Ratio (Zed/C) | Cycle Ratio (Zed/C) | Stripped ELF | Parity |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| `bddicken_loops` | `40` | `192.43` | `1.18` | **`0.006x`** | **`0.001x`** | `191.8 KB` | 4-way SHA-256 |
| `bddicken_fibonacci` | `37` | `74.47` | `1.05` | **`0.014x`** | **`0.002x`** | `181.2 KB` | 4-way SHA-256 |
| `bddicken_hello_world` | `1` | `0.90` | `0.25` | **`0.282x`** | **`0.005x`** | `0.5 KB` | 4-way SHA-256 |
| `spectral_norm` | `2,000` | `250.72` | `146.12` | **`0.583x`** | **`0.713x`** | `223.4 KB` | 4-way SHA-256 |
| `mandelbrot` | `4,000` | `1,107.37` | `681.54` | **`0.615x`** | **`0.625x`** | `200.4 KB` | 4-way SHA-256 |
| `graph_dijkstra` | `100,000` | `22.36` | `14.64` | **`0.655x`** | **`0.514x`** | `232.5 KB` | 4-way SHA-256 |
| `fannkuch_redux` | `11` | `2,878.24` | `2,165.27` | **`0.752x`** | **`0.740x`** | `225.5 KB` | 4-way SHA-256 |
| `json_escape_scan` | `1,000,000` | `771.70` | `613.70` | **`0.795x`** | **`0.805x`** | `219.8 KB` | 4-way SHA-256 |
| `bddicken_levenshtein` | `72` | `62.29` | `55.82` | **`0.896x`** | **`0.907x`** | `242.7 KB` | 4-way SHA-256 |
| `nbody` | `5,000,000` | `438.61` | `404.42` | **`0.922x`** | **`0.891x`** | `275.9 KB` | 4-way SHA-256 |
| `word_freq_hash` | `500,000` | `24.11` | `38.99` | `1.617x` | `1.607x` | `223.6 KB` | 4-way SHA-256 |
| **Geomean (11 workloads)** | — | — | — | **`0.327x`** | **`0.159x`** | **all `< 280 KB`** | **11/11 PASS** |

### Post-`#111`–`#122` + `libzed 72f3fbd` Live Core-0 Hardware-PMU Refresh (`zedc 14288c432`, 17 Workloads)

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

### Post-Wave `#72`–`#82` Live Core-0 Hardware-PMU Refresh (`zedc 286bda3da`, 16 Suites)

Fresh 5-sample median Core-0 hardware-PMU measurements (`ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1`, `gcc -O3 -march=native -flto -ffp-contract=off -std=c11` vs. `zedc build --dot-assign --strip --no-dwarf --opt release`, recorded in [`results/post_wave82_pmu_refresh.json`](results/post_wave82_pmu_refresh.json)) including Wave P2B SoA BCE, `#73` symbolic loop BCE, `#77` linalg/quant SIMD, `#78` ParFork, `#79` Tarjan SCC, `#81` HW `vsqrtsd`/`floor`/`ceil`/`trunc`, and `#82` UMP-3A loop-carried record SROA:

| Benchmark | Group | `bench_n` | C11 `-O3` (ms) | Zed AOT (ms) | Wall Ratio (Zed/C) | Cycle Ratio (Zed/C) | Insn Ratio (Zed/C) | Stripped ELF | Parity |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| `graph_dijkstra` | Core 8 | `100,000` | `98.96` | `51.37` | **`0.519x`** | **`0.615x`** | **`0.980x`** | `222.2 KiB` | SHA-256 PASS |
| `binary_trees` | Core 8 | `18` | `4,807.89` | `2,647.79` | **`0.551x`** | **`0.536x`** | **`0.741x`** | `207.0 KiB` | 4-way PASS |
| `mandelbrot` | Core 8 | `4,000` | `3,960.15` | `2,384.43` | **`0.602x`** | **`0.626x`** | `1.055x` | `189.0 KiB` | 4-way PASS |
| `spectral_norm` | Core 8 | `2,000` | `873.73` | `624.16` | **`0.714x`** | **`0.715x`** | **`0.767x`** | `213.4 KiB` | 4-way PASS |
| `json_escape_scan` | Core 8 | `1,000,000` | `1,108.23` | `848.14` | **`0.765x`** | **`0.727x`** | `1.733x` | `234.7 KiB` | SHA-256 PASS |
| `fannkuch_redux` | Core 8 | `11` | `10,707.20` | `8,827.45` | **`0.824x`** | **`0.749x`** | **`0.938x`** | `214.7 KiB` | SHA-256 PASS |
| `nbody` | Core 8 | `5,000,000` | `1,332.43` | `1,192.85` | **`0.895x`** | **`0.881x`** | `1.581x` | `266.1 KiB` | 4-way PASS |
| `word_freq_hash` | Core 8 | `500,000` | `93.85` | `160.45` | `1.710x` | `1.580x` | `1.741x` | `213.8 KiB` | SHA-256 PASS |
| **Core-8 Geomean** | **7/8 beat C** | — | — | — | **`0.766x`** (`1.31x` faster) | **`0.760x`** | `1.128x` | **`220.1 KiB`** mean | **8/8 PASS** |
| `codec_packet_roundtrip` | Wave `#72`–`#82` | `10,000` | `130.95` | `109.50` | **`0.836x`** | **`0.763x`** | `4.552x` | `186.6 KiB` | 4-way PASS |
| `hurwitz_quat_rotate` | Wave `#72`–`#82` | `200,000` | `25.62` | `30.32` | `1.184x` | `1.200x` | `1.635x` | `181.4 KiB` | SHA-256 PASS |
| `ad_grad_rosenbrock` | Wave `#72`–`#82` | `4,096` | `11.38` | `21.73` | `1.909x` | `4.387x` | `7.628x` | `216.9 KiB` | 4-way PASS |
| `ump_record_sroa_pipeline` | Wave `#72`–`#82` | `100,000` | `15.61` | `83.36` | `5.340x` | `6.757x` | `5.348x` | `238.0 KiB` | 4-way PASS |
| `ump_interproc_sroa_records` | Wave `#72`–`#82` | `100,000` | `4.81` | `47.40` | `9.847x` | `15.365x` | `19.079x` | `211.2 KiB` | SHA-256 PASS |
| `text_rope_utf8_pipeline` | Wave `#72`–`#82` | `8,192` | `9.13` | `163.83` | `17.944x` | `17.532x` | `14.488x` | `239.3 KiB` | SHA-256 PASS |
| `parallel_shortcircuit_predicates` | Wave `#72`–`#82` | `65,536` | `5.20` | `120.37` | `23.157x` | `54.099x` | `59.025x` | `285.8 KiB` | SHA-256 PASS |
| `grammar_binary_protocol_codec` | Wave `#72`–`#82` | `65,536` | `3.10` | `80.49` | `25.955x` | `71.777x` | `133.233x` | `279.7 KiB` | SHA-256 PASS |
| **All-16 Geomean** | **16/16 `< 300 KB`** | — | — | — | **`2.085x`** | **`2.549x`** | `3.780x` | **max `285.8 KiB`** | **16/16 PASS** |

Core-0 PMU `1x -> 8x` scaling passed across all 6 tested suites (`7.27x`–`7.95x`), while fail-closed negative controls (`benchmarks/c_parity_dashboard/neg_controls.zed`) were cleanly rejected (`quad = 63.51x`, `alloc = 59.30x`, both `> 10.5x`).

## 4-Way Protobuf Shootout (Google C++ vs. Wolaz C++ vs. `anthropics/buffa v0.9.2` Rust vs. Zed AOT)

`benchmarks/protobuf_3way/` benchmarks 4 independent Protobuf implementations (**Google C++ `libprotobuf`** Heap & Arena, **Wolaz C++** Warm/Lazy, **`anthropics/buffa` v0.9.2** Rust Owned/View/Lazy, and **Zed AOT**) across 5 wire-compatible workloads with **60/60** cross-implementation wire interop PASS, 4-way Zed parity PASS (`1462395538`), and all stripped ELFs `< 1 MB` (`bench_wolaz` `105,120 B`, `bench_google` `193,000 B`, `bench_zed` `478,696 B`, `bench_buffa` `608,992 B`). Full tables, charts, and optimization analysis live in **[`benchmarks/protobuf_3way/README.md`](benchmarks/protobuf_3way/README.md)**.

| Workload | Op | Google Heap (`insns` / `ns`) | Google Arena (`insns` / `ns`) | Wolaz (`insns` / `ns`) | Buffa Owned (`insns` / `ns`) | Buffa View (`insns` / `ns`) | Buffa Lazy (`insns` / `ns`) | Zed AOT (`insns` / `ns`, `0 B` heap) |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `telemetry_flat` | Ser | `1,959` / `387` | `2,181` / `550` | `619` / `287` | `1,216` / `376` | `879` / `239` | — | `7,860` / `2,162` |
| `telemetry_flat` | Deser | `3,229` / `909` | `3,454` / `924` | `3,126` / `879` | `2,626` / `648` | `2,134` / `532` | `2,101` / `870` | `32,738` / `8,533` |
| `packed_varints` | Ser | `82,088` / `13,042` | `80,903` / `13,099` | `25,900` / `3,573` | `50,394` / `9,358` | `33,577` / `6,028` | — | `152,250` / `21,914` |
| `packed_varints` | Deser | `43,699` / `8,047` | `42,515` / `9,473` | `98,265` / `20,277` | `32,448` / `6,435` | `35,403` / `6,296` | `35,415` / `6,359` | **`83,061` / `11,124`** (beats Wolaz `1.18x`) |
| `deep_nested_tree` | Ser | `28,185` / `7,415` | `19,150` / `4,668` | `3,785` / `1,065` | `12,298` / `3,118` | `5,638` / `896` | — | `35,761` / `6,166` |
| `deep_nested_tree` | Deser | `32,387` / `8,299` | `23,360` / `5,878` | `16,196` / `3,382` | `18,771` / `4,886` | `17,500` / `4,789` | `16,112` / `3,490` | `37,752` / `5,465` |
| `wide_selective_route` | Ser | `11,091` / `2,478` | `10,044` / `2,133` | `2,043` / `564` | `4,149` / `920` | `2,464` / `318` | — | `31,129` / `6,351` |
| `wide_selective_route` | Deser | `9,337` / `2,326` | `8,300` / `2,153` | `6,472` / `1,263` | `5,675` / `1,189` | `3,778` / `629` | `3,675` / `593` | **`8,200` / `1,190`** (beats Google Heap & Arena) |
| `map_and_strings` | Ser | `29,235` / `8,957` | `26,967` / `7,945` | `1,997` / `524` | `15,676` / `4,104` | `1,974` / `314` | — | `43,762` / `8,836` |
| `map_and_strings` | Deser | `25,061` / `8,986` | `22,689` / `7,093` | `14,311` / `4,528` | `16,250` / `5,264` | `10,657` / `3,656` | `10,527` / `3,752` | `33,071` / `5,323` |

## Lightweight Pure-Zed ML Benchmarks (3 Workloads — Zed vs. GCC `-O3` C)

Following Zed's compiler-pushdown architecture (thin declarative library kernels, heavy lowering/vectorization in `zedc`), three standalone ML benchmarks mirror `zed/lib/ml/{llama,torch,jax}` against GCC `-O3 -march=native -flto` C references with bit-identical SHA-256 stdout parity:

| Benchmark | Domain | `smoke_n` | `bench_n` | Primary Workload Characteristics |
| --- | --- | ---: | ---: | --- |
| `ml_llama_q4_gemv` | Quantized LLM decode | `20` | `120` | GGUF `Q4_0 × Q8_0` GEMV, RMSNorm, RoPE, rolling KV-cache attention, SwiGLU MLP |
| `ml_torch_autograd` | Autograd & AdamW | `20` | `120` | Dependent-shape 2-layer MLP forward, analytic reverse-mode VJP/AD, decoupled AdamW |
| `ml_jax_vmap_scan` | Functional ML & SI units | `50` | `500` | Batched `vmap(grad(f))` + diagonal SSM/RNN `lax.scan` + compile-time erased SI physical units |

![Pure-Zed ML benchmarks vs GCC -O3 C](docs/charts/ml_vs_c_bar.svg)

![Pure-Zed ML 1..N-core thread scaling](docs/charts/ml_scaling.svg)

## Compiler-Pushdown Benchmarks (2 Workloads — Zed vs. GCC `-O3` C)

Two additional standalone C-vs-Zed workloads isolate automatic recursive-to-wavefront DP lowering and nested-loop optimization (`nested_licm`, `iv_mod_sr`, SIMD, and multicore) with bit-identical SHA-256 stdout parity:

| Benchmark | Domain | `smoke_n` | `bench_n` | Primary Workload Characteristics |
| --- | --- | ---: | ---: | --- |
| `levenshtein_rec` | Recursive-to-DP wavefront | `8` | `11` | Naive textbook recursive 2D Levenshtein edit distance vs. C two-row DP baseline |
| `loops_u` | Nested-loop LICM & SIMD | `1,000` | `10,000` | Ben Dicken classic `10k × 10k` hoistable loop (`j % u`) + non-hoistable dependent sibling (`(i + j) % u`) |

## Cross-Function Zero-RAM Fusion Benchmarks (3 Workloads — Zed vs. Modular GCC `-O3` C)

Three standalone C-vs-Zed workloads benchmark inter-procedural producer-consumer collection pipelines where Zed's `cross_fn_fuse` pass eliminates intermediate heap allocations completely (`0 B` RAM) and streams elements in CPU registers, compared head-to-head against clean, idiomatic modular C baselines (`gcc -O3 -march=native -flto`):

| Benchmark | Domain | `smoke_n` | `bench_n` | Primary Workload Characteristics |
| --- | --- | ---: | ---: | --- |
| `fusion_pipeline_3stage` | Vertical 3-stage fusion | `20,000` | `2,000,000` | Modular `sum_all(keep_even(scale_up(xs)))` cross-function map/filter/reduce pipeline |
| `fusion_range_squares` | Source-free range fusion | `20,000` | `2,000,000` | Modular `sum_all(gen_squares(n))` range generator -> consumer pipeline |
| `fusion_horizontal_fanout` | Horizontal fan-out fusion | `20,000` | `2,000,000` | Modular `p = produce(xs); sum_all(p) + max_all(p)` multi-consumer fan-out |

## Fairness & Reproducibility Rules

1. **Idiomatic, optimal single-threaded code in every language.** No reference language is artificially slowed down or restricted from standard release optimizations:
   - **C:** `gcc -O3 -march=native -flto -ffp-contract=off -std=c11 ... -lm`
   - **C++:** `g++ -O3 -march=native -flto -ffp-contract=off -std=c++20 ...` (strict IEEE-754 rounding matching ISO C11, Rust, Go, Java, Julia, and Python while preserving full `-O3 -march=native -flto` vectorization)
   - **Rust:** `rustc -C opt-level=3 -C target-cpu=native -C lto -C codegen-units=1 ...` (safe Rust with `#![forbid(unsafe_code)]`)
   - **Go:** `go build ...`
   - **Java:** `javac` + `java` (both cold process and warm steady-state JIT timing via `ZED_BENCH_WARM_ITERS`)
   - **Julia:** `julia -O3 --startup-file=no ...` (both cold process and warm steady-state JIT timing via `ZED_BENCH_WARM_ITERS`)
   - **Python:** `python3 ...` (standard library only)
   - **Zed:** `zedc build --dot-assign --strip --no-dwarf --opt speed ...` (pure `DotAssign` Zed, zero `unsafe`, `< 1 MB` stripped standalone ELF, zero compiler symbols/RPATHs)
2. **100% offline, zero external dependencies.** Every implementation builds and runs using only its language's standard library.
3. **Bit-identical canonical stdout across all implementations.** Every benchmark accepts a single integer CLI parameter `N` and produces deterministic stdout verified by SHA-256 across all 8 languages on the 13 cross-language suites (`104/104`) and across C and Zed on the 8 C-vs-Zed suites (`16/16`, `120/120` total) on both `smoke_n` and `bench_n`.
4. **Honest measurement.** `scripts/run_bench.zed` supports CPU core pinning (`--pin-cores`), multi-sample median and IQR wall-clock reporting, cold vs. warm timing for JIT runtimes (Java, Julia), peak RSS via `/usr/bin/time -v`, stripped native executable size, hardware PMU counters (`instructions:u`, `cycles:u`, `branch-misses:u`, `cache-misses:u`) via `perf stat`, and Markdown report generation (`--report BENCHMARK_REPORT.md`).

## Directory Layout

```text
Makefile                              Unified targets: charts, bench, bench-zed, multicore-pmu, ml, http-arena, all
manifest.json                         Suite specification, flags, expected outputs & SHA-256 digests
BENCHMARK_REPORT.md                   Published pinned-core cross-language report & optimization priorities
HTTP_ARENA_REPORT.md                  Published HttpArena multi-protocol report (Zed vs. C & Rust)
docs/index.html                       Static HTML visual gallery referencing all pure-Zed SVG charts
results/bench_full.json               Raw multi-sample wall, warm-JIT, RSS, ELF size & PMU JSON baseline
results/scaling_1to16.json            Raw 1..16-core scaling & hardware-PMU JSON baseline
results/http_arena.json               Raw HttpArena throughput, p50/p99/p99.9 latency, PMU 1x->8x & 1..16 scaling JSON
benchmarks/<name>/{c,cpp,rust,go,java,julia,python,zed}/
benchmarks/http_arena/                15-category HttpArena suite (pure-Zed stack, C11, safe Rust, Containerfile, README)
benchmarks/levenshtein_dp/variants/   2D indexed-family Zed, hand-lowered Zed, and OpenMP tiled-wavefront C references
benchmarks/levenshtein_dp/WAVEFRONT_ANALYSIS.md   What zedc emits for the recurrence & wavefront lowering targets
charts/                               Auto-generated pure-Zed libzed.charting SVG charts (overview, binary sizes, per-benchmark, HttpArena, 1-16 scaling)
docs/charts/                          Auto-generated pure-Zed libzed.charting ML comparison & 1..N-core scaling charts
scripts/run_all.sh                    Unified single-core + 1..16-core + ML + pure-Zed SVG chart regeneration pipeline (--zed-only supported)
scripts/plot_charts.zed                Pure-Zed libzed.charting SVG generator (auto-invoked by run_bench.zed & run_scaling_1to16.zed)
scripts/plot_http_arena.zed            Pure-Zed libzed.charting SVG generator for charts/http_arena_*.svg
scripts/plot_ml_charts.zed             Pure-Zed libzed.charting SVG generator for docs/charts/ml_{vs_c_bar,scaling}.svg
scripts/plot_multicore_charts.zed      Pure-Zed libzed.charting SVG generator for charts/multicore_{speedup_curves,efficiency_pmu}.svg
scripts/verify_all.sh                 Build and verify 114/114 bit-identical stdout parity (13×8 cross-lang + 5×2 C-vs-Zed)
scripts/run_bench.zed                  Pinned-core timing, RSS, binary size, PMU & Markdown report runner
scripts/run_http_arena.zed             HttpArena build, ELF audit, 45/45 parity, Core-0 PMU 1x->8x, live TCP & 1..16 scaling runner
scripts/run_ml_benchmarks.zed          Pure-Zed ML vs. GCC -O3 C + 1..N-core scaling & ELF audit runner
scripts/run_scaling_1to16.zed          1-to-16 core Zed scalability curve: wall, PMU, IPC, speedup, efficiency, RSS, parity
scripts/run_multicore_scaling.zed      Unified 1..16-core hardware-PMU runner across core + bddicken + ML suites (JSON, CSV, auto-charts)
```

## Quick Start

Type-check and format-verify all `.zed` benchmark and runner packages with `zedc` (set `ZED_LIBZED_DIR=/path/to/libzed` to include `scripts/` packages importing `libzed`):

```bash
find benchmarks -name '*.zed' -print0 | xargs -0 -n1 zedc check --deny-warnings --dot-assign
zedc fmt --check benchmarks scripts
```

Regenerate all pure-Zed SVG charts cleanly from existing JSON results:

```bash
make charts
# or:
./scripts/run_all.sh --charts-only
```

Verify all 114 implementations build cleanly and produce bit-identical output on `smoke_n` (override `ZEDC=/path/to/zedc` if `zedc` is not on `PATH`):

```bash
bash scripts/verify_all.sh --mode smoke
```

Run separated build and pinned-core verification phases (inspect your host CPU topology with `lscpu -e` and set `PIN_CORES` to an idle physical core list, or omit `taskset` / `--pin-cores` on small or shared hosts):

```bash
PIN_CORES="0-3"
bash scripts/verify_all.sh --build-only
taskset -c "$PIN_CORES" bash scripts/verify_all.sh --run-only --mode smoke
```

Capture reproducible timing, RSS, binary size, hardware PMU metrics, and Markdown report:

```bash
zedc run --dot-assign scripts/run_bench.zed -- --mode smoke --samples 3 --no-build --pin-cores "$PIN_CORES" \
  --out results/smoke.json --report results/smoke_report.md
```

Run full-scale benchmarks (excluding slower interpreted runs if desired via `--langs`):

```bash
zedc run --dot-assign scripts/run_bench.zed -- --mode bench --samples 5 --no-build --pin-cores "$PIN_CORES" \
  --out results/bench.json --report BENCHMARK_REPORT.md
```

Re-benchmark only Zed after a compiler optimization and merge cleanly into `results/bench_full.json` (auto-regenerating `BENCHMARK_REPORT.md` and all `charts/*.svg`):

```bash
make bench-zed
# or with 1..16-core PMU scaling + ML + pure-Zed SVG chart regeneration:
./scripts/run_all.sh --zed-only --mode bench --pin-cores 0 --cores 1,2,4,8,12,16 --require-pmu
```

Regenerate `BENCHMARK_REPORT.md` and all pure-Zed SVG charts from an existing JSON without re-running:

```bash
zedc run --dot-assign scripts/run_bench.zed -- --render-only results/bench_full.json --report BENCHMARK_REPORT.md
```

Verify a subset of workloads (e.g. while iterating on one benchmark):

```bash
bash scripts/verify_all.sh --mode smoke --benches levenshtein_dp,graph_dijkstra
```

## 1-to-16 Core Hardware-PMU Scalability Curve (Zed)

Two complementary runners cover 1..16-core scalability:

1. **`scripts/run_multicore_scaling.zed`** — Unified core + `bddicken` + ML (`--suite core|bddicken|ml|all`) scalability runner supporting `--cores 1,2,4,8,12,16` and `--all-cores` (`1..=16`). Pins threads via `taskset` with `ZED_THREADS=k ZED_RT_WORKERS=k`, collects Linux `perf stat` hardware PMU counters (`instructions`, `cycles`, `cache-misses`), wall-clock median/IQR ms, peak RSS KiB, enforces 100% bit-identical stdout SHA-256 parity (`1-core == N-core`), writes `results/multicore_scaling.{json,csv}`, and automatically invokes `scripts/plot_multicore_charts.zed` to emit `charts/multicore_speedup_curves.svg` and `charts/multicore_efficiency_pmu.svg`. Uses `--require-pmu` (fail-closed) for hardware-PMU runs and `--allow-wall-fallback` for CI/sandbox smoke checks.
2. **`scripts/run_scaling_1to16.zed`** — Detailed physical-core curve runner with `--base-core`, `--cpu-order`, SMT-sibling rejection (`--allow-smt`), and Markdown table rendering (`--render-only`).

```bash
# Unified 1..16-core hardware-PMU sweep across core + ML suites (fail-closed):
zedc run --dot-assign scripts/run_multicore_scaling.zed -- --cores 1,2,4,8,16 --suite all --mode bench --require-pmu

# Full 1..=16 core sweep across all benchmarks:
zedc run --dot-assign scripts/run_multicore_scaling.zed -- --all-cores --suite all --mode bench --require-pmu

# CI / sandbox smoke run with graceful wall-clock fallback:
zedc run --dot-assign scripts/run_multicore_scaling.zed -- --cores 1,2,4 --suite core --mode smoke --allow-wall-fallback

# Full pipeline (single-core + 1..16-core PMU + all pure-Zed SVG charts):
make all
# or:
./scripts/run_all.sh --mode bench --cores 1,2,4,8,16 --require-pmu

# Light end-to-end check with run_scaling_1to16.zed (smoke N, 1 sample) on two workloads, away from core 0:
zedc run --dot-assign scripts/run_scaling_1to16.zed -- --quick --benches levenshtein_dp,nbody --cores 1,2,4 --base-core 4

# Full curve on an idle host (JSON + Markdown ready to embed in BENCHMARK_REPORT.md):
zedc run --dot-assign scripts/run_scaling_1to16.zed -- --mode bench --samples 5 --no-build --require-pmu \
  --out results/scaling_1to16.json --report results/scaling_1to16.md

# Re-render the Markdown from an existing JSON:
zedc run --dot-assign scripts/run_scaling_1to16.zed -- --render-only results/scaling_1to16.json --report results/scaling_1to16.md
```

## HttpArena Multi-Protocol Benchmark Runner

Run the complete 15-category HttpArena suite (0-drift `zedc fmt --check`, `< 1 MB` stripped ELF audit, 45/45 exact byte-level FNV-1a checksum parity, live loopback TCP verification, fail-closed negative controls, Core-0 serialized hardware-PMU `1x -> 8x` scaling, 1-to-16 physical-core scaling, JSON/Markdown report, and pure-Zed SVG charts):

```bash
ZED_BENCH_REQUIRE_PMU=1 zedc run --dot-assign scripts/run_http_arena.zed -- \
  --samples 5 --out results/http_arena.json --report HTTP_ARENA_REPORT.md
```

Regenerate `HTTP_ARENA_REPORT.md` and `charts/http_arena_*.svg` from `results/http_arena.json` without re-running:

```bash
zedc run --dot-assign scripts/run_http_arena.zed -- --render-only results/http_arena.json --report HTTP_ARENA_REPORT.md
```

## License & Attribution

Licensed under the MIT License (see [`LICENSE`](LICENSE)). The five classic algorithmic kernels (`nbody`, `spectral_norm`, `binary_trees`, `mandelbrot`, and `fannkuch_redux`) follow the standard problem definitions from The Computer Language Benchmarks Game, implemented freshly in each language for consistent CLI handling and deterministic checksum output.
