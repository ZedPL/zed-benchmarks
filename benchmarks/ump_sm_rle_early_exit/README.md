# `ump_sm_rle_early_exit`

**Unified Memory Plan — Law M4 (Producer–Consumer State-Machine Product Co-Specialization).**

Multi-state producer `decode_rle(n)` decodes `n` deterministic run-length-encoded `(run, token)` pairs (with a 3-token marker `[42, 99, 7]` embedded at 60% of the stream) into a flat token array, piped into stateful consumer `find_marker_pos(tokens)` scanning for `[42, 99, 7]` with early exit.

## Build & Run
```bash
# C11 baseline
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -Wall -Wextra -Werror c/main.c -lm -o ump_sm_rle_early_exit_c
./ump_sm_rle_early_exit_c 16384

# Pure Zed (AOT ELF)
zedc fmt --check zed/main.zed
zedc check --deny-warnings --dot-assign zed/main.zed
zedc build --dot-assign --strip --no-dwarf --opt release -o ump_sm_rle_early_exit_zed zed/main.zed
zedc check-exe --dot-assign ump_sm_rle_early_exit_zed zed/main.zed
./ump_sm_rle_early_exit_zed 16384

# Core-0 Hardware-PMU 1x -> 8x scaling
taskset -c 0 env ZED_BENCH_REQUIRE_PMU=1 zedc bench --require-pmu --dot-assign --size 2048 --runs 5 zed/main.zed
```

## Reference Outputs (Bit-Identical Across C & Zed)
- `N = 2048` (`smoke_n`): `n=2048 pos=2457 sum=49364`
- `N = 16384` (`bench_n`): `n=16384 pos=19661 sum=393380`
