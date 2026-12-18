# `scaling_1to16` — 1-to-16 Core Hardware-PMU Multicore Scaling Suite vs. C11 OpenMP/pthreads

Deterministic multicore scaling suite comparing five pure-Zed multicore runtime workloads against GCC `-O3` C11 OpenMP/pthreads baselines across `1, 2, 4, 8, 12, 16` thread/core configurations with bit-identical SHA-256 parity and `ZED_RT_ASSERT_UNIQUE=1` (`live_objects() == 0`) verification.

## Workloads

| Workload | Zed Runtime Primitive | C11 `-O3` Baseline | Parity Contract |
| --- | --- | --- | --- |
| `par_fork` | 16-branch `ParFork` fan-out + `&&&`/`|||` short-circuit | OpenMP `#pragma omp parallel for` | `mode=... n=... branches=16 all_ok=1 digest=...` |
| `par_fold` | Associative canonical-tree `ParFold` (`>< (+)`, `>< (max)`) | OpenMP `reduction(+:total) reduction(max:max_item)` | `items=... total=... max_item=...` |
| `wavefront_2d` | 2D Levenshtein `rec_dp` -> tiled wavefront (`abi_gen_wave_tiled`) | OpenMP anti-diagonal tiled wavefront (`TILE=64`) | `m=... n=... dist=... row_chk=... col_chk=...` |
| `sharded_event_loop` | 16-shard priority `EventLoop` (hi/mid/lo queues + backpressure) | POSIX `pthreads` static shard partitioning | `shards=16 events_per_shard=... processed=... chk=...` |
| `dbsp_inc_join` | 16-shard DBSP bilinear incremental Z-set equijoin | OpenMP `#pragma omp parallel for` | `shards=16 batches=... join_sum=... snap=... chk=...` |

## Negative Controls (`zed/neg_controls.zed`)

- `quad`: deliberate `O(n^2)` loop (~64× instruction growth on `1x -> 8x`), verifying the Core-0 PMU gate rejects complexity regressions (`< 10.5x` hard cap).
- `non_o1`: deliberate `O(n)` loop (~8× instruction growth on `1x -> 8x`), verifying the `O(1)` short-circuit gate rejects non-constant work (`<= 1.5x` cap).

## Quick Start

```bash
cd benchmarks/scaling_1to16
chmod +x run_sweep.sh
make ZEDC=/path/to/zedc all
make ZEDC=/path/to/zedc sweep CORES="1 2 4 8 12 16" SAMPLES=3
```

See `../../SCALING_1TO16_REPORT.md` for measured hardware-PMU results, Zed vs. C11 comparison tables, and multicore runtime contention analysis.
