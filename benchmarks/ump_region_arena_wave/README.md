# `ump_region_arena_wave`

**Unified Memory Plan — UMP-3B (Wave-Scoped Connected Allocations).**

Request-wave loop executing `N` waves where each wave allocates a connected graph
of temporary records, tuples, and arrays (`WaveHeader`, `WaveNode`, 8-element
payload `[int]`), computes a scalar wave digest, and drops the entire wave cluster
at wave exit.

## Build & Run
```bash
# C11 baseline
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -Wall -Wextra -Werror \
  c/main.c -lm -o ump_region_arena_wave_c
./ump_region_arena_wave_c 16384

# Pure Zed (AOT ELF)
zedc fmt --check zed/main.zed
zedc check --deny-warnings --dot-assign zed/main.zed
zedc build --dot-assign --strip --no-dwarf --opt release \
  -o ump_region_arena_wave_zed zed/main.zed
zedc check-exe --dot-assign ump_region_arena_wave_zed zed/main.zed
./ump_region_arena_wave_zed 16384

# Core-0 Hardware-PMU 1x -> 8x scaling
taskset -c 0 env ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 \
  zedc bench --require-pmu --dot-assign --size 2048 --runs 5 zed/main.zed
```

## Reference Outputs (Bit-Identical Across C & Zed)
- `N = 2048` (`smoke_n`): `n=2048 waves=2048 digest=13041013`
- `N = 16384` (`bench_n`): `n=16384 waves=16384 digest=221862823`

## Latest Core-0 Measurements (`zedc` `3171612ed`, Pinned Core 0)

| Metric | Value |
| --- | ---: |
| C11 `-O3 -march=native -flto` (`N = 16,384`) | 8,989,195 ins / 1,868,033 cyc (2.174 ms min) |
| Zed `--opt off` AOT (`N = 16,384`) | 104,446,497 ins / 22,402,153 cyc (19.043 ms min) |
| Zed `--opt release` AOT (`N = 16,384`) | 11,446,549 ins / 2,693,941 cyc (1.476 ms min) |
| Rel / Off Retired-Instruction Ratio | 0.110x (9.12x reduction) |
| Zed `--opt release` / C11 `-O3` (Instructions) | 1.27x (down from 10.95x before sprint) |
| Core-0 PMU AOT Scaling (`2,048 -> 16,384`) | `1,649,983 -> 11,446,549` ins (6.94x) |
| Core-0 PMU `zedc bench` (`2,048 -> 16,384`) | `4,787,264 -> 38,276,162` ins (8.00x) |
| Core-0 PMU Arena Bytes (`2,048 -> 16,384`) | `180,224 -> 1,441,792 B` (8.00x, 0 mallocs) |
| Stripped AOT ELF Size | 227,616 B (222 KiB) (`< 1 MB`, 0 compiler syms) |
