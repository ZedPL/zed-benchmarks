# ZedPL C-Parity Shootout & Tiny-Binary Dashboard

Unified 14-workload cross-language benchmark suite comparing idiomatic pure-Zed AOT binaries
(`zedc build --strip --no-dwarf --opt release`) against idiomatic naive C11 baselines
(`gcc -O3 -march=native -std=c11`) with pinned Core-0 Linux hardware PMU counters
(`ZED_BENCH_REQUIRE_PMU=1`), strict ownership checks (`ZED_RT_ASSERT_UNIQUE=1`),
4-way bit-identical parity verification, `< 1 MB` stripped ELF tracking, and fail-closed
negative controls.

![ZedPL C-Parity Shootout](../../charts/c_parity_shootout.svg)

## Results Summary (Core-0 Hardware PMU, 5-Run Median)

### Core 8 C-Parity Benchmarks (8/8 Sweep `<= 1.00x` vs `gcc -O3`)

| Benchmark | Canonical `N` | C11 `-O3` (ms) | Zed AOT (ms) | Wall (Zed/C11) | PMU Inst (Zed/C11) | Zed ELF | PMU `1x -> 8x` | Parity |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | --- | --- |
| `spectral_norm` | 500 | 29.523 | 10.305 | **0.35x** | 0.79x | 223 KB | — | 4-way PASS |
| `fannkuch_redux` | 10 | 432.667 | 200.776 | **0.46x** | 0.97x | 225 KB | — | 4-way PASS |
| `graph_dijkstra` | 2,000 | 5.335 | 3.052 | **0.57x** | 1.82x | 236 KB | 3.44x (`preferred`) | 4-way PASS |
| `binary_trees` | 14 | 90.628 | 59.442 | **0.66x** | **0.70x** | 258 KB | 10.68x (`O(n log n)`) | 4-way PASS |
| `word_freq_hash` | 20,000 | 14.454 | 11.175 | **0.77x** | 2.25x | 223 KB | 5.67x (`preferred`) | 4-way PASS |
| `mandelbrot` | 800 | 80.971 | 63.138 | **0.78x** | 1.06x | 201 KB | — | 4-way PASS |
| `nbody` | 500,000 | 51.872 | 45.982 | **0.89x** | 1.58x | 275 KB | 7.97x (`preferred`) | 4-way PASS |
| `json_escape_scan` | 20,000 | 16.411 | 16.343 | **1.00x** | 2.43x | 218 KB | 4.73x (`preferred`) | 4-way PASS |

### Language Coverage Suite (`benchmarks/lang_suite/`, 6 Workloads)

| Benchmark | Default `N` | C11 `-O3` (ms) | Zed AOT (ms) | Wall (Zed/C11) | PMU Inst (Zed/C11) | PMU Cyc (Zed/C11) | Zed ELF | `zedc bench` PMU | Parity |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- | --- |
| `dbsp_graph_delta` | 16,384 | 8.219 | 6.003 | **0.73x** | 8.55x | 3.14x | 230 KB | 7.31x (`preferred`) | 4-way PASS |
| `adt_expr_eval` | 4,096 | 2.914 | 4.469 | 1.53x | 22.21x | 5.93x | 254 KB | 8.79x (`preferred`) | 4-way PASS |
| `grammar_log_parse` | 4,096 | 3.996 | 10.756 | 2.69x | 71.88x | 14.82x | 270 KB | 7.98x (`preferred`) | 4-way PASS |
| `exact_bigint_rat` | 1,024 | 25.873 | 87.907 | 3.40x | 6.48x | 4.20x | 210 KB | 8.00x (`preferred`) | 4-way PASS |
| `hurwitz_ad_grad` | 8,192 | 2.949 | 56.077 | 19.02x | 219.77x | 52.25x | 262 KB | 7.96x (`preferred`) | 4-way PASS |
| `closure_pipeline` | 16,384 | 4.527 | 108.913 | 24.06x | 130.80x | 76.70x | 250 KB | 9.23x (`hard-cap`) | 4-way PASS |

### Fail-Closed Negative Controls (`neg_controls.zed`)

Both quadratic/allocation regressions exceed the `10.5x` hard cap on `1x -> 8x` (`N=500 -> 4000`)
Core-0 hardware PMU instructions and are deterministically rejected:

- `quad` (`O(n^2)` arithmetic loop): `30,784,444 -> 1,952,725,804` instructions (**63.43x > 10.5x**, REJECTED)
- `alloc` (`O(n^2)` temporary vector growth): `42,142,750 -> 2,490,789,897` instructions (**59.10x > 10.5x**, REJECTED)

## Reproducing Locally

```bash
# 1. Build Core-0 PMU runner and fail-closed negative controls
make -C benchmarks/c_parity_dashboard ZEDC=zedc

# 2. Measure a single binary with Core-0 pinning and hardware PMU
ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 \
  /tmp/cparity-bin/pmu_run --pin-core0 -- /tmp/cparity-bin/binary_trees_zed 14

# 3. Regenerate the pure-Zed SVG dashboard (zero Python dependencies)
zedc run --opt release --dot-assign benchmarks/c_parity_dashboard/chart_svg.zed \
  > charts/c_parity_shootout.svg
```

Machine-readable measurements are stored in [`baseline.json`](baseline.json).
