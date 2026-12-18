# `ump7_perceus_unique`

**UMP-7 (§6.0) — Static Perceus Unique Mutation Loops vs. Idiomatic C11 `-O3`.**

Exercises in-place `Unique` (`rc == 1`) mutation loops on `[int]` (`set`, `push`, `pop` with zero `RC=2` fallback traps via `else #outOfBounds -> []`) and `Map(int, int)` (`set` / update across 64 buckets), paired with a separate `Shared` (`rc == 2`) aliased caller verifying persistent CoW immutability.

## Build & Run

```bash
# C11 baseline
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -Wall -Wextra -Werror c/main.c -lm -o ump7_perceus_unique_c
./ump7_perceus_unique_c 32768

# Pure Zed (AOT ELF)
zedc fmt --check zed/main.zed
zedc check --deny-warnings --dot-assign zed/main.zed
zedc doc --strict-links zed/main.zed
ZED_RT_ASSERT_UNIQUE=1 zedc test --dot-assign zed/main.zed
zedc build --dot-assign --strip --no-dwarf --opt release -o ump7_perceus_unique_zed zed/main.zed
zedc check-exe --dot-assign ump7_perceus_unique_zed zed/main.zed
./ump7_perceus_unique_zed 32768

# Core-0 Hardware-PMU 1x -> 8x scaling
taskset -c 0 env ZED_RT_ASSERT_UNIQUE=1 ZED_BENCH_REQUIRE_PMU=1 zedc bench --require-pmu --dot-assign --size 2048 --runs 5 zed/main.zed
```

## Reference Outputs (Bit-Identical Across C11 & Zed)

- `N = 64`: `n=64 arr_sum=19887 map_sum=1137760 shared_orig=136 shared_mut=343`
- `N = 32768`: `n=32768 arr_sum=8120444 map_sum=962819 shared_orig=136 shared_mut=1013`

## Core-0 Measurements (`N = 32,768`, Pinned Core 0)

| Metric | Value |
| --- | ---: |
| C11 `-O3 -march=native -flto` | 3.860 ms (4,065,753 insns) |
| Zed `--opt off` AOT | 13.642 ms (47,440,923 insns) |
| Zed `--opt release` AOT | 12.352 ms (38,238,042 insns) |
| Zed `--opt release` / C11 `-O3` | 3.20x wall (9.40x insns) |
| PMU `bench_ump7_perceus_array` (`2048 -> 16384`) | 7.95x insns, 7.98x heap (`90,392 -> 721,248 B`) |
| PMU `bench_ump7_perceus_map` (`2048 -> 16384`) | 6.60x insns, **1.00x heap** (`10,064 -> 10,064 B`) |
| Stripped AOT ELF Size | 334,112 B (326 KiB) (`< 1 MB`, 0 debug/RPATH/compiler syms) |
