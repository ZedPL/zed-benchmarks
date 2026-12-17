# `ump_set_idempotent_reduce`

**Unified Memory Plan — Law M3 (Idempotent Set Elision).**

Producer `build_tag_set(n)` inserts `n` deterministic tags with duplicates into a `Set(int)`, and consumer `max_and_has_target(s, q)` reduces with commutative, associative, idempotent `max` and checks membership for both a present tag (`20`) and a missing tag (`9999`).

## Build & Run
```bash
# C11 baseline
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -Wall -Wextra -Werror c/main.c -lm -o ump_set_idempotent_reduce_c
./ump_set_idempotent_reduce_c 16384

# Pure Zed (AOT ELF)
zedc fmt --check zed/main.zed
zedc check --deny-warnings --dot-assign zed/main.zed
zedc build --dot-assign --strip --no-dwarf --opt release -o ump_set_idempotent_reduce_zed zed/main.zed
zedc check-exe --dot-assign ump_set_idempotent_reduce_zed zed/main.zed
./ump_set_idempotent_reduce_zed 16384

# Core-0 Hardware-PMU 1x -> 8x scaling
taskset -c 0 env ZED_BENCH_REQUIRE_PMU=1 zedc bench --require-pmu --dot-assign --size 2048 --runs 5 zed/main.zed
```

## Reference Outputs (Bit-Identical Across C & Zed)
- `N = 2048` (`smoke_n`): `n=2048 max=4095 hit=1 miss=0`
- `N = 16384` (`bench_n`): `n=16384 max=4096 hit=1 miss=0`
