# ZedPL C-Parity Shootout & Tiny-Binary Dashboard

Unified 14-workload cross-language benchmark suite comparing idiomatic pure-Zed AOT binaries
(`zedc build --strip --no-dwarf --opt release`) against idiomatic naive C11 baselines
(`gcc -O3 -march=native -std=c11`) with pinned Core-0 Linux hardware PMU counters
(`ZED_BENCH_REQUIRE_PMU=1`), strict ownership checks (`ZED_RT_ASSERT_UNIQUE=1`),
bit-exact C11/AOT/JIT parity verification, `< 1 MB` stripped ELF tracking, and fail-closed
negative controls.

![ZedPL C-Parity Shootout](../../charts/c_parity_shootout.svg)

## Results Summary (Core-0 Hardware PMU, 5-Run Median)

### Core 8 C-Parity Benchmarks (r182+ Refresh: 7/8 Beat `gcc -O3`, **0.69x** Wall / **0.74x** Cycles Geomean)

| Benchmark | Canonical `N` | C11 `-O3` (ms) | Zed AOT (ms) | Wall (Zed/C11) | PMU Inst (Zed/C11) | PMU Cyc (Zed/C11) | Zed ELF | PMU `1x -> 8x` | Parity |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- | --- |
| `mandelbrot` | 4,000 | 2,305.172 | 965.379 | **0.42x** | 1.05x | **0.63x** | 238 KB | — | EXACT PASS |
| `binary_trees` | 18 | 1,904.481 | 894.916 | **0.47x** | **0.72x** | **0.51x** | 262 KB | 10.87x (`O(n log n)`) | EXACT PASS |
| `graph_dijkstra` | 100,000 | 33.994 | 18.877 | **0.56x** | 1.14x | **0.56x** | 274 KB | 3.27x (`preferred`) | EXACT PASS |
| `spectral_norm` | 2,000 | 321.177 | 211.139 | **0.66x** | **0.77x** | **0.72x** | 262 KB | — | EXACT PASS |
| `nbody` | 5,000,000 | 593.225 | 438.168 | **0.74x** | 1.59x | **0.89x** | 274 KB | 7.97x (`preferred`) | EXACT PASS |
| `json_escape_scan` | 1,000,000 | 376.401 | 307.495 | **0.82x** | 1.79x | **0.74x** | 286 KB | 4.20x (`preferred`) | EXACT PASS |
| `fannkuch_redux` | 11 | 5,562.840 | 4,594.230 | **0.83x** | **0.94x** | **0.72x** | 262 KB | — | EXACT PASS |
| `word_freq_hash` | 100,000 | 6.934 | 9.815 | 1.42x | 1.88x | 1.51x | 262 KB | 5.66x (`preferred`) | EXACT PASS |

### Remaining Gap Profile (Workloads `> 1.05x` Cycles vs C11)

Only **`word_freq_hash`** (`1.51x` cycles, `1.42x` wall, `1.88x` retired instructions at `N = 100,000`)
remains above `1.05x` of `gcc -O3 -march=native`. Disassembly (`objdump -d`) of the unstripped AOT
binary confirms all divisions/modulos are already strength-reduced (`0` `idiv`/`div` instructions) and
pinpoints three exact remaining cycle hotspots:

1. **`scan_bytes` + `probe_slot` (contified `zed_fn_10`, ~100k table probes + ~115k chunk loads):**
   Every `ht[sl]`, `ht.set(sl, new_ew)`, and `buf[wi]` emits out-of-line FFI calls
   (`zed_jit_array_get_owned`, `zed_jit_pvec_set_restitute`, `zed_jit_user_atom_id`, `zed_rt_dec_rc`)
   because `init_table`'s recursive `push` length (`16384`) and contified `nc = min(buf.len(), 30000000)`
   are not propagated as static in-bounds facts for inline flat-array loads/stores.
2. **`gen_corpus` (`zed_fn_2`, ~115k chunk appends):**
   Emits out-of-line `zed_jit_pvec_push_owned` on every 7-byte `U56` chunk push versus C11's single
   pre-sized `malloc(cap)` + raw byte store.
3. **`heapsort` (`zed_fn_5`) & `collect_entries` (`zed_fn_12`, `<= 4,096` unique words):**
   Out-of-line `zed_jit_array_get_owned` / `zed_jit_pvec_set_restitute` FFI calls during sift-down swaps.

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

- `quad` (`O(n^2)` arithmetic loop): `30,788,136 -> 1,952,729,786` instructions (**63.42x > 10.5x**, REJECTED)
- `alloc` (`O(n^2)` temporary vector growth): `38,769,426 -> 2,264,733,731` instructions (**58.42x > 10.5x**, REJECTED)

## Reproducing Locally

```bash
# 1. Build Core-0 PMU runner and fail-closed negative controls
make -C benchmarks/c_parity_dashboard ZEDC=zedc

# 2. Measure a single binary with Core-0 pinning and hardware PMU
ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 \
  /tmp/cparity-bin/pmu_run --pin-core0 -- /tmp/cparity-bin/binary_trees_zed 18

# 3. Regenerate the pure-Zed SVG dashboard (zero Python dependencies)
zedc run --opt release benchmarks/c_parity_dashboard/chart_svg.zed \
  > charts/c_parity_shootout.svg
```

Machine-readable measurements are stored in [`baseline.json`](baseline.json).
