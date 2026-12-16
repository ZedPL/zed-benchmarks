# `parallel_worksteal_reduce`

Deterministic compute-heavy map-reduce benchmark comparing an idiomatic single-threaded modular C11 baseline (`gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -lm`) against a pure Zed comprehension + associative fold `>< (+)` (`zedc build --dot-assign --strip --no-dwarf --opt speed`) with zero-RAM deforestation (`0 -> 0 B` heap).

## Workload

- **CLI parameter `N`**: number of independent map-reduce items (clamped to `1..=5,000,000`).
  - `smoke_n = 1,024`
  - `medium_n = 16,384`
  - `bench_n = 200,000`
- **Per-item compute kernel (`idx = 0..N-1`)**:
  1. Seed `v = 100000 + (idx mod 65536)` and iterate the Collatz trajectory (`v/2` if even, `3*v + 1` if odd) until `v == 1` (bounded at `512` steps), tracking step count `steps` and maximum value `peak`.
  2. Mix `(steps, peak, idx)` through a two-stage Horner modular polynomial (`mod 1000003`).
  3. Fold all `N` item results via associative integer addition (`>< (+) else #empty -> 0` in Zed).
- **Output format**: `items=<N> total=<sum>\n`
  - `smoke_n = 1,024`: `items=1024 total=595515750` (`sha256: 6d00092f35ecfafbcdc1fcb13668b903606bd7aea3e296f94b185f870003356c`)
  - `medium_n = 16,384`: `items=16384 total=8183884563` (`sha256: 43356bfea92a406ab952e5c27eb1406e83209eabb21faa9af839da96f81463ac`)
  - `bench_n = 200,000`: `items=200000 total=97764572343` (`sha256: 9d8a13e9c6f203e9ad4430f7a631a955e8b4a0a3fd7d453bbf5a86f9b7f1dca3`)

## Build & Run

```sh
# C baseline
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 c/main.c -o par_c -lm
./par_c 200000

# Zed AOT
zedc build --dot-assign --strip --no-dwarf --opt speed -o par_zed zed/main.zed
./par_zed 200000

# Hardware-PMU 1x -> 8x scaling
ZED_BENCH_REQUIRE_PMU=1 zedc bench --require-pmu --dot-assign --size 1024 zed/main.zed
```
