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

## Latest Core-0 Measurements (`zedc` `824efb6b9`, Pinned Core 0)

| Metric | Value |
| --- | ---: |
| C11 `-O3 -march=native -flto` (`N = 16,384`) | 1.770 ms |
| Zed `--opt off` AOT (`N = 16,384`) | 13.395 ms |
| Zed `--opt release` AOT (`N = 16,384`) | 8.587 ms |
| Rel / Off Ratio | 0.641x |
| Zed `--opt release` / C11 `-O3` | 4.85x |
| Core-0 PMU Retired Instructions (`2,048 -> 16,384`) | `10,265,336 -> 82,117,373` (8.00x) |
| Core-0 PMU Heap Bytes (`2,048 -> 16,384`) | `753,664 -> 6,029,312 B` (8.00x) |
| Stripped AOT ELF Size | 260,384 B (254 KiB) (`< 1 MB`, 0 debug/RPATH/compiler syms) |
