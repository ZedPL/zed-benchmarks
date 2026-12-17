# `ump_unique_cow_poly`

**Unified Memory Plan — UMP-1B + UMP-2 (Static Perceus `rc == 1` Elision & Polyvariant Ownership Specialization).**

Private helper `mutate_buf(xs, step)` mutates elements via `ArraySet` and `ArrayPush`, called both inside a hot `N`-step loop with a `Unique` (`rc == 1`) buffer and from a separate caller passing a `Shared` (`rc == 2`) aliased buffer whose original contents remain intact.

## Build & Run
```bash
# C11 baseline
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -Wall -Wextra -Werror c/main.c -lm -o ump_unique_cow_poly_c
./ump_unique_cow_poly_c 16384

# Pure Zed (AOT ELF)
zedc fmt --check zed/main.zed
zedc check --deny-warnings --dot-assign zed/main.zed
zedc build --dot-assign --strip --no-dwarf --opt release -o ump_unique_cow_poly_zed zed/main.zed
zedc check-exe --dot-assign ump_unique_cow_poly_zed zed/main.zed
./ump_unique_cow_poly_zed 16384

# Core-0 Hardware-PMU 1x -> 8x scaling
taskset -c 0 env ZED_BENCH_REQUIRE_PMU=1 zedc bench --require-pmu --dot-assign --size 2048 --runs 5 zed/main.zed
```

## Reference Outputs (Bit-Identical Across C & Zed)
- `N = 2048` (`smoke_n`): `n=2048 uniq_sum=1035093 shared_orig=36 shared_mut=195`
- `N = 16384` (`bench_n`): `n=16384 uniq_sum=8232075 shared_orig=36 shared_mut=478`

## Latest Core-0 Measurements (`zedc` `824efb6b9`, Pinned Core 0)

| Metric | Value |
| --- | ---: |
| C11 `-O3 -march=native -flto` (`N = 16,384`) | 1.646 ms |
| Zed `--opt off` AOT (`N = 16,384`) | 2.255 ms |
| Zed `--opt release` AOT (`N = 16,384`) | 1.921 ms |
| Rel / Off Ratio | 0.852x |
| Zed `--opt release` / C11 `-O3` | 1.17x |
| Core-0 PMU Retired Instructions (`2,048 -> 16,384`) | `640,355 -> 5,001,773` (7.81x) |
| Core-0 PMU Heap Bytes (`2,048 -> 16,384`) | `66,720 -> 525,544 B` (7.88x) |
| Stripped AOT ELF Size | 272,672 B (266 KiB) (`< 1 MB`, 0 debug/RPATH/compiler syms) |
