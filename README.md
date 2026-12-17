# zed-benchmarks

Standalone cross-language benchmark suite comparing single-threaded performance, memory footprint, executable size, and hardware performance counters across **C, C++, Rust, Go, Java, Julia, Python, and Zed** standalone AOT executables, plus **1..16-core hardware-PMU scalability** for Zed.

## Cross-Language Visual Summary (Pure-Zed `libzed.charting`)

![Overall geometric mean across all benchmarks relative to GCC -O3 C](charts/geomean_summary.svg)

![Cross-language overview relative to GCC -O3 C](charts/overview_vs_c.svg)

![Zed 1-to-16 physical-core scalability](charts/scaling_1to16.svg)

![Zed 1-to-16 core speedup curves with geometric mean and ideal linear reference](charts/multicore_speedup_curves.svg)

![Zed 1-to-16 core parallel efficiency and hardware-PMU retired-instruction overhead](charts/multicore_efficiency_pmu.svg)

![Standalone stripped native executable sizes](charts/binary_size.svg)

Full per-benchmark 3-panel SVG charts (Wall Time, Retired Instructions, and Peak RSS across all 8 languages, rendered in pure Zed via `libzed.charting`) and raw tables live in **[`BENCHMARK_REPORT.md`](BENCHMARK_REPORT.md)** and the static visual gallery in **[`docs/index.html`](docs/index.html)**, and are regenerated automatically on every `scripts/run_bench.zed`, `scripts/run_scaling_1to16.zed`, `scripts/run_multicore_scaling.zed`, or `make charts` / `scripts/run_all.sh` run.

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
