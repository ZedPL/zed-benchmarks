# `ump_interproc_sroa_records`

**Unified Memory Plan — UMP-3A (Inter-Procedural Record/Tuple SROA).**

Multi-stage pure pipeline passing and returning 4-field structural records `{ x, y, vx, vy }` across
private helper functions (`apply_accel`, `apply_drag`, `integrate_pos`, `step_body`) inside a hot
`N`-step fixed-point physics integrator loop.

## Build & Run
```bash
# C11 baseline
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -Wall -Wextra -Werror \
  c/main.c -lm -o ump_interproc_sroa_records_c
./ump_interproc_sroa_records_c 100000

# Pure Zed (AOT ELF)
zedc fmt --check zed/main.zed
zedc check --deny-warnings --dot-assign zed/main.zed
zedc build --dot-assign --strip --no-dwarf --opt release \
  -o ump_interproc_sroa_records_zed zed/main.zed
zedc check-exe --dot-assign ump_interproc_sroa_records_zed zed/main.zed
./ump_interproc_sroa_records_zed 100000

# Core-0 Hardware-PMU 1x -> 8x scaling
taskset -c 0 env ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 \
  zedc bench --require-pmu --dot-assign --size 12500 --runs 5 zed/main.zed
```

## Reference Outputs (Bit-Identical Across C & Zed)
- `N = 16`: `n=16 x=2045 y=2422 vx=207 vy=211`
- `N = 12500` (`smoke_n`): `n=12500 x=907222 y=137420 vx=971 vy=888`
- `N = 100000` (`bench_n`): `n=100000 x=644418 y=449734 vx=951 vy=908`

## Core-0 Hardware-PMU Measurements (`zedc` `6c7a8fcb9`, Pinned Core 0)

| Metric | BEFORE (`int`) | AFTER (refined) | C11 `-O3 -flto` | AFTER vs C11 |
| --- | ---: | ---: | ---: | ---: |
| PMU Insns (`12.5k->100k`) | `2.86M -> 22.88M` | `0.83M -> 6.65M` | — | **3.44x vs BEFORE** |
| PMU Scaling (`1x -> 8x`) | `7.99x` | `7.98x` | — | PASS (`<= 9.0x`) |
| PMU Heap Bytes | `0 -> 0 B` | `0 -> 0 B` | `0 B` | **0 B (SROA)** |
| AOT Insns (`N = 100k`) | `10,485,490` | `6,810,451` | `7,417,696` | **1.09x fewer** |
| AOT Insns (`N = 1M`) | `102,737,255` | `65,987,212` | `73,117,736` | **1.11x fewer** |
| AOT Cycles (`N = 1M`) | `23,620,267` | `16,319,022` | `17,678,223` | **1.08x fewer** |
| AOT Wall (`N = 1M`, med) | `30.591 ms` | `23.537 ms` | `23.755 ms` | **1.01x faster** |
| Stripped AOT ELF Size | `211,232 B` | `207,136 B` | `15,984 B` | `< 1 MB`, 0 syms |
