# `hashmap_word_counts`

Deterministic high-churn `Map(int, int)` insert, lookup, update, and frequency-histogram fold comparing idiomatic pure Zed (`zed/main.zed`) against a clean modular C11 open-addressing hash table (`c/main.c`).

## Workload
1. **High-churn event stream (`N` events):** Generates `N` `(key, delta)` updates (`seed = 314159265`) over `key_space = max(N div 4, 16)` integer keys with a 35% hot-key / 65% uniform distribution, reading the existing count (`#notFound -> 0`) and updating it in place.
2. **Histogram fold:** Iterates `0..<key_space` over the final table, accumulating total count, max count, 3-bucket frequency histogram (`<= 5`, `6..=20`, `> 20`), and a canonical 32-bit FNV-1a digest.

## Build & Run
```bash
# C11 baseline
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -Wall -Wextra -Werror c/main.c -lm -o hashmap_word_counts_c
strip --strip-all hashmap_word_counts_c
./hashmap_word_counts_c 16384

# Pure Zed (AOT ELF)
zedc fmt --check zed/main.zed
zedc check --deny-warnings --dot-assign zed/main.zed
zedc build --strip --opt release --dot-assign zed/main.zed -o hashmap_word_counts_zed
zedc check-exe --dot-assign hashmap_word_counts_zed zed/main.zed
./hashmap_word_counts_zed 16384

# Hardware-PMU 1x -> 8x scaling
ZED_BENCH_REQUIRE_PMU=1 zedc bench --require-pmu --dot-assign --size 1024 --runs 5 zed/main.zed
```

## Reference Outputs (Bit-Identical Across C & Zed)
- `N = 256`: `events=256 unique=63 hits=193 total=1021 max=84 hist=12/41/10 chk=4d89978b`
- `N = 2048`: `events=2048 unique=504 hits=1544 total=8231 max=100 hist=80/349/75 chk=374b9403`
- `N = 16384`: `events=16384 unique=4043 hits=12341 total=65254 max=99 hist=570/2858/615 chk=3aacd9f6`
- `N = 131072`: `events=131072 unique=32247 hits=98825 total=523852 max=113 hist=4317/23145/4785 chk=e3f84724`
