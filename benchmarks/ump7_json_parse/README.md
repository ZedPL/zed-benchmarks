# `ump7_json_parse`

**UMP-7 (§6.0) — Deterministic JSON Parser & Structural Aggregator vs. Idiomatic C11 `-O3`.**

Synthesizes a deterministic JSON array of `N` nested objects (escaped strings, signed integers, booleans, nested integer arrays) in `O(n)` via `[Utf8String]` + `.concat(",")`, then structurally parses every byte to count `(objs, arrs, strs, nums, bools)` and sum all parsed integers.

## Build & Run

```bash
# C11 baseline
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -Wall -Wextra -Werror c/main.c -lm -o ump7_json_parse_c
./ump7_json_parse_c 8192

# Pure Zed (AOT ELF)
zedc fmt --check zed/main.zed
zedc check --deny-warnings --dot-assign zed/main.zed
zedc doc --strict-links zed/main.zed
ZED_RT_ASSERT_UNIQUE=1 zedc test --dot-assign zed/main.zed
zedc build --dot-assign --strip --no-dwarf --opt release -o ump7_json_parse_zed zed/main.zed
zedc check-exe --dot-assign ump7_json_parse_zed zed/main.zed
./ump7_json_parse_zed 8192

# Core-0 Hardware-PMU 1x -> 8x scaling
taskset -c 0 env ZED_RT_ASSERT_UNIQUE=1 ZED_BENCH_REQUIRE_PMU=1 zedc bench --require-pmu --dot-assign --size 512 --runs 5 zed/main.zed
```

## Reference Outputs (Bit-Identical Across C11 & Zed)

- `N = 64`: `n=64 objs=64 arrs=65 strs=384 nums=320 bools=64 sum=8743`
- `N = 8192`: `n=8192 objs=8192 arrs=8193 strs=49152 nums=40960 bools=8192 sum=34735584`

## Core-0 Measurements (`N = 8,192`, Pinned Core 0)

| Metric | Value |
| --- | ---: |
| C11 `-O3 -march=native -flto` | 15.359 ms (34,318,637 insns) |
| Zed `--opt off` AOT | 178.601 ms (641,141,140 insns) |
| Zed `--opt release` AOT | 102.705 ms (368,068,018 insns) |
| Zed `--opt release` / C11 `-O3` | 6.69x wall (10.72x insns) |
| PMU `bench_ump7_json_parse` (`512 -> 4096`) | 8.34x insns (`63,851,566 -> 532,516,233`), 8.01x heap (`483,709 -> 3,876,713 B`) |
| Stripped AOT ELF Size | 293,152 B (286 KiB) (`< 1 MB`, 0 debug/RPATH/compiler syms) |
