# `ump_map_pipeline_m2c`

**Unified Memory Plan — Law M2c (Map-to-Map Pipeline Deforestation).**

Producer `build_metric_map(n)` populates `n` pairwise-distinct entries into a `Map(int, int)`, followed by a chained filter (`filter_active_map`), value transformation (`transform_metric_map`), and order-independent commutative/associative fold (`fold_metric_map`) producing `(count, sum, xor)`.

## Build & Run
```bash
# C11 baseline
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -Wall -Wextra -Werror c/main.c -lm -o ump_map_pipeline_m2c_c
./ump_map_pipeline_m2c_c 16384

# Pure Zed (AOT ELF)
zedc fmt --check zed/main.zed
zedc check --deny-warnings --dot-assign zed/main.zed
zedc build --dot-assign --strip --no-dwarf --opt release -o ump_map_pipeline_m2c_zed zed/main.zed
zedc check-exe --dot-assign ump_map_pipeline_m2c_zed zed/main.zed
./ump_map_pipeline_m2c_zed 16384

# Core-0 Hardware-PMU 1x -> 8x scaling
taskset -c 0 env ZED_BENCH_REQUIRE_PMU=1 zedc bench --require-pmu --dot-assign --size 2048 --runs 5 zed/main.zed
```

## Reference Outputs (Bit-Identical Across C & Zed)
- `N = 2048` (`smoke_n`): `n=2048 count=1234 sum=1313573 xor=223647`
- `N = 16384` (`bench_n`): `n=16384 count=9900 sum=10548921 xor=902602`

## Latest Core-0 Measurements (`zedc` `824efb6b9`, Pinned Core 0)

| Metric | Value |
| --- | ---: |
| C11 `-O3 -march=native -flto` (`N = 16,384`) | 3.945 ms |
| Zed `--opt off` AOT (`N = 16,384`) | 16.168 ms |
| Zed `--opt release` AOT (`N = 16,384`) | 13.456 ms |
| Rel / Off Ratio | 0.832x |
| Zed `--opt release` / C11 `-O3` | 3.41x |
| Core-0 PMU Retired Instructions (`2,048 -> 16,384`) | `6,881,104 -> 59,404,922` (8.63x) |
| Core-0 PMU Heap Bytes (`2,048 -> 16,384`) | `586,008 -> 4,671,600 B` (7.97x) |
| Stripped AOT ELF Size | 260,384 B (254 KiB) (`< 1 MB`, 0 debug/RPATH/compiler syms) |
