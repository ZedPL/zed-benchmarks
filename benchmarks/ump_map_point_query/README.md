# `ump_map_point_query`

**Unified Memory Plan — Law M2a (Overwrite-Exact Duplicate-Key Point-Query Inversion).**

Producer `build_config_updates(n)` emits `n` updates with deliberate duplicate key overwrites (`k = i mod 1024`, deterministic 31-bit LCG values), and consumer `query_hot_keys(m)` probes 4 fixed keys (`17`, `511`, `1023`, and guaranteed `#notFound` miss `2047`).

## Build & Run
```bash
# C11 baseline
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -Wall -Wextra -Werror c/main.c -lm -o ump_map_point_query_c
./ump_map_point_query_c 16384

# Pure Zed (AOT ELF)
zedc fmt --check zed/main.zed
zedc check --deny-warnings --dot-assign zed/main.zed
zedc build --dot-assign --strip --no-dwarf --opt release -o ump_map_point_query_zed zed/main.zed
zedc check-exe --dot-assign ump_map_point_query_zed zed/main.zed
./ump_map_point_query_zed 16384

# Core-0 Hardware-PMU 1x -> 8x scaling
taskset -c 0 env ZED_BENCH_REQUIRE_PMU=1 zedc bench --require-pmu --dot-assign --size 2048 --runs 5 zed/main.zed
```

## Reference Outputs (Bit-Identical Across C & Zed)
- `N = 2048` (`smoke_n`): `n=2048 q0=691000738 q1=581572948 q2=764419924 q3=-1 sum=2036993609`
- `N = 16384` (`bench_n`): `n=16384 q0=1217838498 q1=1437778260 q2=668518228 q3=-1 sum=3324134985`

## Latest Core-0 Measurements (`zedc` `824efb6b9`, Pinned Core 0)

| Metric | Value |
| --- | ---: |
| C11 `-O3 -march=native -flto` (`N = 16,384`) | 1.384 ms |
| Zed `--opt off` AOT (`N = 16,384`) | 1.979 ms |
| Zed `--opt release` AOT (`N = 16,384`) | 1.844 ms |
| Rel / Off Ratio | 0.932x |
| Zed `--opt release` / C11 `-O3` | 1.33x |
| Core-0 PMU Retired Instructions (`2,048 -> 16,384`) | `916,274 -> 3,772,302` (4.12x) |
| Core-0 PMU Heap Bytes (`2,048 -> 16,384`) | `163,864 -> 163,864 B` (1.00x) |
| Stripped AOT ELF Size | 252,192 B (246 KiB) (`< 1 MB`, 0 debug/RPATH/compiler syms) |
