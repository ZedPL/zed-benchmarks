# `dbsp_reactive_window`

High-throughput reactive sliding-window aggregation benchmark comparing an idiomatic modular C11 ring-buffer + keyed-bucket baseline (`gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -lm`) against a pure Zed incremental sliding-window delta-update pipeline (`zedc build --dot-assign --strip --no-dwarf --opt speed`) using Perceus `RC=1` in-place persistent-array updates (`0 B/event` steady-state heap growth).

## Workload

- **CLI parameter `N`**: number of deterministic `(key, delta)` stream updates (clamped to `1..=10,000,000`).
  - `smoke_n = 1,024`
  - `medium_n = 16,384`
  - `bench_n = 1,000,000`
- **Window & stream parameters**:
  - Fixed sliding window `W = 64`, keyed buckets `K = 16` (`0..=15`).
  - Deterministic LCG stream: `seed = (seed * 1664525 + 1013904223) mod 1073741824`, `key = (seed div 65536) mod 16`, `delta = ((seed div 256) mod 201) - 100`.
- **Per-event incremental delta maintenance**:
  1. Evict expired slot `i mod 64` once `i >= 64`, retracting `old_delta` from `grp_sum[old_key]` and `win_sum` and decrementing `grp_cnt[old_key]`.
  2. Insert `(key, delta)` into slot `i mod 64`, incrementing `grp_sum[key]`, `grp_cnt[key]`, and `win_sum`.
  3. Fold observable reactive view accumulators `acc_win += win_sum` and `acc_grp += grp_sum[key] * grp_cnt[key]`, plus final keyed snapshot `snap`.
- **Output format**: `events=<N> win_cnt=<W_eff> win_sum=<sum> acc_win=<acc> acc_grp=<acc> snap=<snap>\n`
  - `smoke_n = 1,024`: `events=1024 win_cnt=64 win_sum=-20 acc_win=-215926 acc_grp=-133059 snap=-45984` (`sha256: 9c08d963c60332dbdb1df379ec4b938d6ea92ca5040416d39ddffab30a442de9`)
  - `medium_n = 16,384`: `events=16384 win_cnt=64 win_sum=-492 acc_win=-756718 acc_grp=-548708 snap=-22241` (`sha256: 7821f18ad0488b6efd505366f9be5c4c24dfaba95624bbed5b5a47081d2fccb4`)
  - `bench_n = 1,000,000`: `events=1000000 win_cnt=64 win_sum=681 acc_win=-128508 acc_grp=2999349 snap=74136` (`sha256: 8a5bf329a22d890f58057ace6dcfbcdde849a1e52b46da03dff42e6f255e54ae`)

## Build & Run

```sh
# C baseline
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 c/main.c -o dbsp_c -lm
./dbsp_c 1000000

# Zed AOT
zedc build --dot-assign --strip --no-dwarf --opt speed -o dbsp_zed zed/main.zed
./dbsp_zed 1000000

# Hardware-PMU 1x -> 8x scaling
ZED_BENCH_REQUIRE_PMU=1 zedc bench --require-pmu --dot-assign --size 1024 zed/main.zed
```
