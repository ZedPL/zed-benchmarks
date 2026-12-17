# `ump_closure_ho_stream`

**Unified Memory Plan — Non-Escaping Higher-Order Closures (`FrameCallable`).**

Streams `n` deterministic integers through higher-order filter, transform, and fold helpers (`filter_stream`, `map_stream`, `fold_stream`) parameterized by capturing closures, targeting zero-heap `FrameCallable` stack-frame closure lowering vs. a naive C11 function-pointer + heap-environment baseline.

## Build & Run
```bash
# C11 baseline
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -Wall -Wextra -Werror c/main.c -lm -o ump_closure_ho_stream_c
./ump_closure_ho_stream_c 16384

# Pure Zed (AOT ELF)
zedc fmt --check zed/main.zed
zedc check --deny-warnings --dot-assign zed/main.zed
zedc build --dot-assign --strip --no-dwarf --opt release -o ump_closure_ho_stream_zed zed/main.zed
zedc check-exe --dot-assign ump_closure_ho_stream_zed zed/main.zed
./ump_closure_ho_stream_zed 16384

# Core-0 Hardware-PMU 1x -> 8x scaling
taskset -c 0 env ZED_BENCH_REQUIRE_PMU=1 zedc bench --require-pmu --dot-assign --size 2048 --runs 5 zed/main.zed
```

## Reference Outputs (Bit-Identical Across C & Zed)
- `N = 2048` (`smoke_n`): `n=2048 sum=2595060 xor=504`
- `N = 16384` (`bench_n`): `n=16384 sum=20764690 xor=25630`
