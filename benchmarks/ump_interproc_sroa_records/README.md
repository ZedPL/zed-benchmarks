# `ump_interproc_sroa_records`

**Unified Memory Plan — UMP-3A (Inter-Procedural Record/Tuple SROA).**

Multi-stage pure pipeline passing and returning 4-field structural records `{ x, y, vx, vy }` across private helper functions (`apply_accel`, `apply_drag`, `integrate_pos`, `step_body`) inside a hot `N`-step fixed-point physics integrator loop.

## Build & Run
```bash
# C11 baseline
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -Wall -Wextra -Werror c/main.c -lm -o ump_interproc_sroa_records_c
./ump_interproc_sroa_records_c 100000

# Pure Zed (AOT ELF)
zedc fmt --check zed/main.zed
zedc check --deny-warnings --dot-assign zed/main.zed
zedc build --dot-assign --strip --no-dwarf --opt release -o ump_interproc_sroa_records_zed zed/main.zed
zedc check-exe --dot-assign ump_interproc_sroa_records_zed zed/main.zed
./ump_interproc_sroa_records_zed 100000

# Core-0 Hardware-PMU 1x -> 8x scaling
taskset -c 0 env ZED_BENCH_REQUIRE_PMU=1 zedc bench --require-pmu --dot-assign --size 12500 --runs 5 zed/main.zed
```

## Reference Outputs (Bit-Identical Across C & Zed)
- `N = 12500` (`smoke_n`): `n=12500 x=907222 y=137420 vx=971 vy=888`
- `N = 100000` (`bench_n`): `n=100000 x=644418 y=449734 vx=951 vy=908`

## Latest Core-0 Measurements (`zedc` `824efb6b9`, Pinned Core 0)

| Metric | Value |
| --- | ---: |
| C11 `-O3 -march=native -flto` (`N = 100,000`) | 1.842 ms |
| Zed `--opt off` AOT (`N = 100,000`) | 29.949 ms |
| Zed `--opt release` AOT (`N = 100,000`) | 11.341 ms |
| Rel / Off Ratio | 0.379x |
| Zed `--opt release` / C11 `-O3` | 6.16x |
| Core-0 PMU Retired Instructions (`12,500 -> 100,000`) | `18,264,410 -> 146,101,918` (8.00x) |
| Core-0 PMU Heap Bytes (`12,500 -> 100,000`) | `1,500,120 -> 12,000,120 B` (8.00x) |
| Stripped AOT ELF Size | 235,808 B (230 KiB) (`< 1 MB`, 0 debug/RPATH/compiler syms) |
