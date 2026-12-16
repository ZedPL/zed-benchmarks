# `closure_hof_pipeline`

Deterministic higher-order function and closure-capturing transform, filter, and fold pipeline comparing idiomatic pure Zed closures (`zed/main.zed`) against a clean modular C11 function-pointer + `void* env` closure baseline (`c/main.c`).

## Workload
1. **Input synthesis (`N` elements):** Generates `N` deterministic signed integers in `[-500..=500]` (`seed = 271828182`).
2. **Higher-order closure pipeline (`3` rounds):** For each round `r`:
   - Composes two parameterized capturing affine closures `compose(make_affine(a2, b2), make_affine(a1, b1))`.
   - Applies `map_vec` over all `N` elements.
   - Filters via capturing predicate `(x -> (x mod 17) >= thresh)` using `filter_vec`.
   - Reduces kept elements via `fold_vec` with both a modular sum closure and a salted 32-bit FNV-1a closure.

## Build & Run
```bash
# C11 baseline
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -Wall -Wextra -Werror c/main.c -lm -o closure_hof_pipeline_c
strip --strip-all closure_hof_pipeline_c
./closure_hof_pipeline_c 16384

# Pure Zed (AOT ELF)
zedc fmt --check zed/main.zed
zedc check --deny-warnings --dot-assign zed/main.zed
zedc build --strip --opt release --dot-assign zed/main.zed -o closure_hof_pipeline_zed
zedc check-exe --dot-assign closure_hof_pipeline_zed zed/main.zed
./closure_hof_pipeline_zed 16384

# Hardware-PMU 1x -> 8x scaling
ZED_BENCH_REQUIRE_PMU=1 zedc bench --require-pmu --dot-assign --size 1024 --runs 5 zed/main.zed
```

## Reference Outputs (Bit-Identical Across C & Zed)
- `N = 256`: `elems=256 rounds=3 kept=428 sum=687198 chk=8679e10e`
- `N = 2048`: `elems=2048 rounds=3 kept=3540 sum=105392 chk=bc075f14`
- `N = 16384`: `elems=16384 rounds=3 kept=28768 sum=244906 chk=c74a1844`
- `N = 131072`: `elems=131072 rounds=3 kept=230701 sum=215860 chk=c50123cb`
