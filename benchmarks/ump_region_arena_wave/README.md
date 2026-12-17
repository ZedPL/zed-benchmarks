# `ump_region_arena_wave`

**Unified Memory Plan — UMP-3B (Wave-Scoped Connected Allocations).**

Request-wave loop executing `N` waves where each wave allocates a connected graph of temporary records, tuples, and arrays (`WaveHeader`, `WaveNode`, 8-element payload `[int]`), computes a scalar wave digest, and drops the entire wave cluster at wave exit.

## Build & Run
```bash
# C11 baseline
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -Wall -Wextra -Werror c/main.c -lm -o ump_region_arena_wave_c
./ump_region_arena_wave_c 16384

# Pure Zed (AOT ELF)
zedc fmt --check zed/main.zed
zedc check --deny-warnings --dot-assign zed/main.zed
zedc build --dot-assign --strip --no-dwarf --opt release -o ump_region_arena_wave_zed zed/main.zed
zedc check-exe --dot-assign ump_region_arena_wave_zed zed/main.zed
./ump_region_arena_wave_zed 16384

# Core-0 Hardware-PMU 1x -> 8x scaling
taskset -c 0 env ZED_BENCH_REQUIRE_PMU=1 zedc bench --require-pmu --dot-assign --size 2048 --runs 5 zed/main.zed
```

## Reference Outputs (Bit-Identical Across C & Zed)
- `N = 2048` (`smoke_n`): `n=2048 waves=2048 digest=13041013`
- `N = 16384` (`bench_n`): `n=16384 waves=16384 digest=221862823`
