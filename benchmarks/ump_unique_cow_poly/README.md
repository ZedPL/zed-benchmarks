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
