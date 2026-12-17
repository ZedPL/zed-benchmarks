# `graph_and_dp_suite` — DAG DP, Bellman-Ford, Weighted Intervals & Banded Edit Distance

Apples-to-apples §9.5 benchmark comparing idiomatic Zed (FIP/FBIP in-place unique array updates under `ZED_RT_ASSERT_UNIQUE=1`) against idiomatic naive C11 (`gcc -O3 -march=native`) across four `O(N)` graph and dynamic programming kernels:

1. **DAG Longest-Path & Path-Count DP** (sparse layered DAG, out-degree <= 3)
2. **Bellman-Ford Shortest Paths** (`K = 4` relaxation rounds over `~3N` directed edges)
3. **Weighted Interval Scheduling DP** (bounded-duration predecessor lookup + 1D DP)
4. **Banded Sequence Alignment / Edit Distance DP** (half-band `W = 8`, rolling 17-entry rows)

![graph_and_dp_suite Core-0 PMU Results](graph_and_dp_suite.svg)

## Headline Core-0 Hardware PMU Results (`ZED_BENCH_REQUIRE_PMU=1`, `N = 8,192`)

| Metric | C11 (`-O3 -march=native`) | Zed AOT (`zedc`) | Ratio / Status |
| :--- | ---: | ---: | :--- |
| Output Checksum | `608,414,109` | `608,414,109` | **Bit-for-bit 1:1** |
| Core-0 Instructions | `8,154,471` | `134,425,510` | `16.49x` |
| Core-0 Cycles | `2,086,543` | `23,790,113` | `11.40x` (`5.65` IPC) |
| Peak RSS | `128 KB` | `652 KB` | `5.09x` (FIP in-place) |
| Stripped Zed ELF | `16.4 KB` | `324.4 KB` | **PASS** (`< 1 MB`) |
| Zed `1x -> 8x` Scaling (`2K -> 16K`) | — | `7.94x` | **PASS** (`<= 9.0x` preferred) |
| Neg Controls (`quad` / `alloc`) | — | `48.99x` / `21.14x` | **REJECT** (`> 10.5x` hard cap) |

## Reproducing

```bash
make test
make bench
make neg
make chart
make clean
```
