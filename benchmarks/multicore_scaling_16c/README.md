# `multicore_scaling_16c` — 1-to-16 Core Hardware-PMU Multi-Core Scaling Suite vs. C11 OpenMP/pthreads

Reproducible apples-to-apples multi-core scaling suite comparing four pure-Zed parallel workloads against GCC `-O3` C11 OpenMP/pthreads baselines across `1, 2, 4, 8, 12, 16` thread/core configurations with 4-way differential parity (`--interp == --opt off == --opt release == stripped AOT ELF < 1 MB`), `ZED_RT_ASSERT_UNIQUE=1` (`live_objects() == 0`), Core-0 Hardware-PMU `1x -> 8x` scaling (`ZED_BENCH_REQUIRE_PMU=1`), fail-closed negative controls, and a pure-Zed Okabe-Ito SVG chart (`multicore_scaling_16c.svg`, zero Python/Seaborn/Matplotlib).

![ZedPL 1-to-16 Core Hardware-PMU Scaling vs. C11 OpenMP/pthreads](multicore_scaling_16c.svg)

## Workloads & Stripped AOT ELF Sizes (`< 1 MiB`)

| Workload | Zed Stripped AOT ELF | C11 `-O3` Baseline | Core-0 PMU `1x -> 8x` | 4-Way + MT Parity |
| --- | ---: | --- | ---: | :---: |
| `mandelbrot_tile` | 414 KiB (`424,232 B`) | OpenMP `parallel for reduction(+)` | **7.906×** (`<= 9.0×` pref) | ✅ |
| `par_mergesort` | 482 KiB (`493,864 B`) | OpenMP `parallel for` 16-chunk sort | **9.692×** (`O(n log n)`, `< 10.5×`) | ✅ |
| `par_dijkstra` | 486 KiB (`497,960 B`) | POSIX `pthreads` 16-shard Dijkstra | **9.531×** (`O((V+E) log V)`, `< 10.5×`) | ✅ |
| `par_mapreduce_hash` | 446 KiB (`457,000 B`) | OpenMP `parallel for` 64-bucket hash | **7.465×** (`<= 9.0×` pref) | ✅ |
| `parity_4way` | 618 KiB (`633,128 B`) | Combined `--interp`/`JIT`/`AOT` oracle | — | ✅ |

## Fail-Closed Negative Controls (`zed/neg_controls.zed`)

- `quad` (`O(n^2)`): `864,314 -> 41,169,595` retired instructions (**47.633×** — triggers `< 10.5×` hard-cap rejection).
- `non_o1` (`O(n)`): `663,025 -> 3,762,918` retired instructions (**5.675×** — triggers `<= 1.5×` `O(1)` rejection).

## Reproducible Commands

```bash
cd benchmarks/multicore_scaling_16c
make ZEDC=/path/to/zedc all
make ZEDC=/path/to/zedc sweep CORES="1 2 4 8 12 16" SAMPLES=3
make ZEDC=/path/to/zedc chart
```
