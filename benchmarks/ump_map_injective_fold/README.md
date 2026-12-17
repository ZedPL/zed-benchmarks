# `ump_map_injective_fold`

**Unified Memory Plan — Law M1 (Injective Map Deforestation).**

Producer `build_score_map(n)` emits `n` pairwise-distinct keys (`k = 3 * i + 7`) with deterministic values into a `Map(int, int)`, and separate consumer `fold_score_map(m)` computes an order-independent commutative/associative checksum (`sum`, `xor`) over all `(k, v)` entries.

## Build & Run
```bash
# C11 baseline
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -Wall -Wextra -Werror c/main.c -lm -o ump_map_injective_fold_c
./ump_map_injective_fold_c 16384

# Pure Zed (AOT ELF)
zedc fmt --check zed/main.zed
zedc check --deny-warnings --dot-assign zed/main.zed
zedc build --dot-assign --strip --no-dwarf --opt release -o ump_map_injective_fold_zed zed/main.zed
zedc check-exe --dot-assign ump_map_injective_fold_zed zed/main.zed
./ump_map_injective_fold_zed 16384

# Core-0 Hardware-PMU 1x -> 8x scaling
taskset -c 0 env ZED_BENCH_REQUIRE_PMU=1 zedc bench --require-pmu --dot-assign --size 2048 --runs 5 zed/main.zed
```

## Reference Outputs (Bit-Identical Across C & Zed)
- `N = 2048` (`smoke_n`): `n=2048 count=2048 sum=57468805 xor=131639`
- `N = 16384` (`bench_n`): `n=16384 count=16384 sum=2926743336 xor=1461778`
