# `ump_map_homomorphic_hist`

**Unified Memory Plan — Law M2b (Homomorphic Aggregation Deforestation).**

Producer `build_histogram(n)` accumulates `m[k] = (m[k] else #notFound -> 0) + weight(i)` across 256 buckets, and consumer `total_weight(m)` sums all bucket weights.

## Build & Run
```bash
# C11 baseline
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -Wall -Wextra -Werror c/main.c -lm -o ump_map_homomorphic_hist_c
./ump_map_homomorphic_hist_c 16384

# Pure Zed (AOT ELF)
zedc fmt --check zed/main.zed
zedc check --deny-warnings --dot-assign zed/main.zed
zedc build --dot-assign --strip --no-dwarf --opt release -o ump_map_homomorphic_hist_zed zed/main.zed
zedc check-exe --dot-assign ump_map_homomorphic_hist_zed zed/main.zed
./ump_map_homomorphic_hist_zed 16384

# Core-0 Hardware-PMU 1x -> 8x scaling
taskset -c 0 env ZED_BENCH_REQUIRE_PMU=1 zedc bench --require-pmu --dot-assign --size 2048 --runs 5 zed/main.zed
```

## Reference Outputs (Bit-Identical Across C & Zed)
- `N = 2048` (`smoke_n`): `n=2048 buckets=256 total=100303`
- `N = 16384` (`bench_n`): `n=16384 buckets=256 total=802721`
