# `ump7_map_fusion`

**UMP-7 (§6.0) — Map Producer->Consumer Fusion (Law M1, Law M2a, Law M2b) vs. Idiomatic C11 `-O3`.**

Exercises three modular producer->consumer `Map(int, int)` pipelines written as separate composable functions with zero manual deforestation:
1. **Law M1 (Injective Map Fold):** `build_injective_map(n)` (`k = 3 * i + 7`) -> `fold_injective_map(m)` computing `(sum, xor)`.
2. **Law M2a (Homomorphic Histogram):** `build_hist_map(n)` (64 buckets) -> `fold_hist_map(h)` computing `(tot, wsum)`.
3. **Law M2b (Point Query Deforestation):** `build_injective_map(n)` -> `query_point(m, target_k)`.

## Build & Run

```bash
# C11 baseline
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -Wall -Wextra -Werror c/main.c -lm -o ump7_map_fusion_c
./ump7_map_fusion_c 16384

# Pure Zed (AOT ELF)
zedc fmt --check zed/main.zed
zedc check --deny-warnings --dot-assign zed/main.zed
zedc doc --strict-links zed/main.zed
ZED_RT_ASSERT_UNIQUE=1 zedc test --dot-assign zed/main.zed
zedc build --dot-assign --strip --no-dwarf --opt release -o ump7_map_fusion_zed zed/main.zed
zedc check-exe --dot-assign ump7_map_fusion_zed zed/main.zed
./ump7_map_fusion_zed 16384

# Core-0 Hardware-PMU 1x -> 8x scaling
taskset -c 0 env ZED_RT_ASSERT_UNIQUE=1 ZED_BENCH_REQUIRE_PMU=1 zedc bench --require-pmu --dot-assign --size 1024 --runs 5 zed/main.zed
```

## Reference Outputs (Bit-Identical Across C11 & Zed)

- `N = 64`: `n=64 m1_sum=437071 m1_xor=2257 m2a_tot=64 m2a_wsum=2080 m2b_val=830`
- `N = 16384`: `n=16384 m1_sum=2926743336 m1_xor=1461778 m2a_tot=16384 m2a_wsum=532480 m2b_val=47`

## Core-0 Measurements (`N = 16,384`, Pinned Core 0)

| Metric | Value |
| --- | ---: |
| C11 `-O3 -march=native -flto` | 8.298 ms (3,576,466 insns) |
| Zed `--opt off` AOT | 37.828 ms (73,984,770 insns) |
| Zed `--opt release` AOT | 42.016 ms (65,442,192 insns) |
| Zed `--opt release` / C11 `-O3` | 5.06x wall (18.30x insns) |
| PMU `bench_ump7_map_m1` (`1024 -> 8192`) | 8.65x insns, 8.00x heap (`181,520 -> 1,452,824 B`) |
| PMU `bench_ump7_map_m2a` (`1024 -> 8192`) | 4.50x insns, **1.00x heap** (`11,208 -> 11,208 B`) |
| PMU `bench_ump7_map_m2b` (`1024 -> 8192`) | 7.96x insns, 8.00x heap (`163,760 -> 1,310,712 B`) |
| Stripped AOT ELF Size | 346,400 B (338 KiB) (`< 1 MB`, 0 debug/RPATH/compiler syms) |
