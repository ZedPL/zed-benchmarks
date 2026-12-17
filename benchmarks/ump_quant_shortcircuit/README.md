# `ump_quant_shortcircuit`

**Unified Memory Plan — Wave Q1/Q2/Q3 Quantifiers, Witness Search, Partition & Sliding Windows.**

Exercises `.any`, `.all`, `.none`, `.find` (short-circuit witness search), `.count`, `.partition`, and `.windows` over a deterministic `n`-element integer signal, paired with a modular C11 multi-pass baseline.

## Build & Run
```bash
# C11 baseline
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -Wall -Wextra -Werror c/main.c -lm -o ump_quant_shortcircuit_c
./ump_quant_shortcircuit_c 16384

# Pure Zed (AOT ELF)
zedc fmt --check zed/main.zed
zedc check --deny-warnings --dot-assign zed/main.zed
zedc build --dot-assign --strip --no-dwarf --opt release -o ump_quant_shortcircuit_zed zed/main.zed
zedc check-exe --dot-assign ump_quant_shortcircuit_zed zed/main.zed
./ump_quant_shortcircuit_zed 16384

# Core-0 Hardware-PMU 1x -> 8x scaling
taskset -c 0 env ZED_BENCH_REQUIRE_PMU=1 zedc bench --require-pmu --dot-assign --size 2048 --runs 5 zed/main.zed
```

## Reference Outputs (Bit-Identical Across C & Zed)
- `N = 2048` (`smoke_n`): `n=2048 flags=7 wit=902 evens=1024 hi=1033 lo=1015 mono=1896`
- `N = 16384` (`bench_n`): `n=16384 flags=7 wit=902 evens=8184 hi=8277 lo=8107 mono=15182`

## Latest Core-0 Measurements (`zedc` `824efb6b9`, Pinned Core 0)

| Metric | Value |
| --- | ---: |
| C11 `-O3 -march=native -flto` (`N = 16,384`) | 1.347 ms |
| Zed `--opt off` AOT (`N = 16,384`) | 17.362 ms |
| Zed `--opt release` AOT (`N = 16,384`) | 16.586 ms |
| Rel / Off Ratio | 0.955x |
| Zed `--opt release` / C11 `-O3` | 12.31x |
| Core-0 PMU Retired Instructions (`2,048 -> 16,384`) | `10,921,606 -> 87,200,260` (7.98x) |
| Core-0 PMU Heap Bytes (`2,048 -> 16,384`) | `1,546,072 -> 12,364,936 B` (8.00x) |
| Stripped AOT ELF Size | 317,728 B (310 KiB) (`< 1 MB`, 0 debug/RPATH/compiler syms) |
