# ZedPL C-Parity Shootout & Tiny-Binary Dashboard

Unified 14-workload cross-language benchmark suite comparing idiomatic pure-Zed AOT binaries
(`zedc build --strip --no-dwarf --opt release`) against idiomatic naive C11 baselines
(`gcc -O3 -march=native -std=c11`) with pinned Core-0 Linux hardware PMU counters
(`ZED_BENCH_REQUIRE_PMU=1`), strict ownership checks (`ZED_RT_ASSERT_UNIQUE=1`),
4-way bit-identical parity verification, `< 1 MB` stripped ELF tracking, and fail-closed
negative controls.

![ZedPL C-Parity Shootout](../../charts/c_parity_shootout.svg)

## Results Summary (Core-0 Hardware PMU, 5-Run Median)

### Core 8 C-Parity Benchmarks

| Benchmark | Canonical `N` | C11 `-O3` (ms) | Zed AOT (ms) | Wall (Zed/C11) | PMU Inst (Zed/C11) | Zed ELF | PMU `1x -> 8x` | Parity |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | --- | --- |
| `spectral_norm` | 500 | 29.523 | 10.305 | **0.35x** | 0.79x | 223 KB | — | 4-way PASS |
| `fannkuch_redux` | 10 | 432.667 | 200.776 | **0.46x** | 0.97x | 225 KB | — | 4-way PASS |
| `graph_dijkstra` | 2,000 | 5.335 | 3.052 | **0.57x** | 1.82x | 236 KB | 3.44x (`preferred`) | 4-way PASS |
| `word_freq_hash` | 20,000 | 14.454 | 11.175 | **0.77x** | 2.25x | 223 KB | 5.67x (`preferred`) | 4-way PASS |
| `mandelbrot` | 800 | 80.971 | 63.138 | **0.78x** | 1.06x | 201 KB | — | 4-way PASS |
| `nbody` | 500,000 | 51.872 | 45.982 | **0.89x** | 1.58x | 275 KB | 7.97x (`preferred`) | 4-way PASS |
| `json_escape_scan` | 20,000 | 16.411 | 16.343 | **1.00x** | 2.43x | 218 KB | 4.73x (`preferred`) | 4-way PASS |
| `binary_trees` | 14 | 42.315 | 82.839 | **1.96x** | 1.84x | 182 KB | — | 4-way PASS |

### Language Coverage Suite (`benchmarks/lang_suite/`, 6 Workloads)

| Benchmark | Default `N` | C11 `-O3` (ms) | Zed AOT (ms) | Wall (Zed/C11) | PMU Inst (Zed/C11) | Zed ELF | `zedc bench` PMU | Parity |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | --- | --- |
| `dbsp_graph_delta` | 16,384 | 4.780 | 5.881 | 1.23x | 9.03x | 187 KB | 3.30x (`preferred`) | 4-way PASS |
| `adt_expr_eval` | 4,096 | 2.922 | 10.234 | 3.50x | 23.44x | 207 KB | 7.90x (`preferred`) | 4-way PASS |
| `exact_bigint_rat` | 1,024 | 15.558 | 63.806 | 4.10x | 7.50x | 172 KB | 8.00x (`preferred`) | 4-way PASS |
| `hurwitz_ad_grad` | 8,192 | 3.638 | 38.541 | 10.59x | 240.25x | 227 KB | 7.90x (`preferred`) | 4-way PASS |
| `closure_pipeline` | 16,384 | 3.442 | 71.253 | 20.70x | 133.76x | 213 KB | 8.61x (`preferred`) | 4-way PASS |
| `grammar_log_parse` | 4,096 | 0.751 | 32.047 | 42.67x | 476.92x | 228 KB | 8.00x (`preferred`) | 4-way PASS |

### Fail-Closed Negative Controls (`neg_controls.zed`)

Both quadratic/allocation regressions exceed the `10.5x` hard cap on `1x -> 8x` (`N=500 -> 4000`)
Core-0 hardware PMU instructions and are deterministically rejected:

- `quad` (`O(n^2)` arithmetic loop): `30,761,161 -> 1,952,702,593` instructions (**63.48x > 10.5x**, REJECTED)
- `alloc` (`O(n^2)` temporary vector growth): `42,119,523 -> 2,490,766,689` instructions (**59.14x > 10.5x**, REJECTED)

## Reproducing Locally

```bash
# 1. Build Core-0 PMU runner and fail-closed negative controls
make -C benchmarks/c_parity_dashboard ZEDC=zedc

# 2. Measure a single binary with Core-0 pinning and hardware PMU
ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 \
  /tmp/cparity-bin/pmu_run --pin-core0 -- /tmp/cparity-bin/nbody_zed 500000

# 3. Regenerate the pure-Zed SVG dashboard (zero Python dependencies)
zedc run --opt release benchmarks/c_parity_dashboard/chart_svg.zed \
  > charts/c_parity_shootout.svg
```

Machine-readable measurements are stored in [`baseline.json`](baseline.json).
