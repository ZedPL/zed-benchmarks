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
