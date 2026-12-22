# `ump_map_injective_fold`

**Unified Memory Plan — Law M1 (Injective Map Deforestation).**

Producer `build_score_map(n)` emits `n` pairwise-distinct keys (`k = 3 * i + 7`) with
deterministic values into a `Map(int, int)`. Separate single-accumulator consumers
(`count_score_map`, `sum_score_map`, `xor_score_map`) compute order-independent
commutative/associative checksums (`count`, `sum`, `xor`) over all `(k, v)` entries so
Law M1/M2a entry-fold deforestation elides the intermediate map to `0 B`.

## Build & Run
```bash
# C11 baseline
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -Wall -Wextra -Werror \
  c/main.c -lm -o ump_map_injective_fold_c
./ump_map_injective_fold_c 16384

# Pure Zed (AOT ELF)
zedc fmt --check zed/main.zed
zedc check --deny-warnings --dot-assign zed/main.zed
zedc build --dot-assign --strip --no-dwarf --opt release \
  -o ump_map_injective_fold_zed zed/main.zed
zedc check-exe --dot-assign ump_map_injective_fold_zed zed/main.zed
./ump_map_injective_fold_zed 16384

# Core-0 Hardware-PMU 1x -> 8x scaling
taskset -c 0 env ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 \
  zedc bench --require-pmu --dot-assign --size 2048 --runs 5 zed/main.zed
```

## Reference Outputs (Bit-Identical Across C & Zed)
- `N = 2048` (`smoke_n`): `n=2048 count=2048 sum=57468805 xor=131639`
- `N = 16384` (`bench_n`): `n=16384 count=16384 sum=2926743336 xor=1461778`

## Latest Core-0 Measurements (`zedc` `841dd92d3`, Pinned Core 0)

| Metric | Value |
| --- | ---: |
| C11 `-O3 -march=native -flto` (`N = 16,384`) | 9.036 ms med (6.605 ms min), 2,843,098 cyc |
| Zed `--opt off` AOT (`N = 16,384`) | 63.182 ms med (57.024 ms min), 49,337,270 cyc |
| Zed `--opt release` AOT (`N = 16,384`) | 3.730 ms med (1.053 ms min), 689,314 cyc |
| Zed `--opt release` / C11 `-O3` (Cycles) | 0.242x (**4.12x faster** than C11) |
| Zed `--opt release` / C11 `-O3` (Retired Ins) | 0.624x (`1,049,526` vs `1,681,526`) |
| Core-0 PMU Retired Instructions (`2,048 -> 16,384`) | `103,710 -> 824,094` (7.95x) |
| Core-0 PMU Heap Bytes (`2,048 -> 16,384`) | `0 -> 0 B` (-100% heap elision) |
| Stripped AOT ELF Size | 235,216 B (230 KiB, `< 1 MB`, 0 compiler syms) |
