# `tiny_cli_wordcount`

Minimal CLI byte/line/word/checksum counter scanning a deterministic generated `N`-byte multi-line ASCII text stream, stressing both compact stripped binary size for a stateful CLI tool and inner-loop scan throughput.

## Workload

- Generates `N` bytes deterministically from a 31-bit LCG (`SEED_INIT = 20260417`), inserting `'\n'` every 64 bytes (`idx mod 64 == 63`), spaces/tabs at fixed byte-distribution thresholds, and lowercase ASCII letters `'a'..'z'`.
- Runs a single-pass finite-state word/line counter and folds every byte into a 32-bit FNV-1a checksum with zero heap growth (`O(1)` memory).

## Build & Run

```bash
# C11 baseline
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -Wall -Wextra -Werror c/main.c -lm -o tiny_cli_wordcount_c
strip tiny_cli_wordcount_c
./tiny_cli_wordcount_c 65536

# Pure Zed (stripped AOT)
zedc build --strip --no-dwarf --opt release --dot-assign zed/main.zed -o tiny_cli_wordcount_zed
./tiny_cli_wordcount_zed 65536

# 4-way Zed parity (interp == opt-off == opt-release == AOT)
zedc run --diff-interp --dot-assign zed/main.zed -- 65536

# Hardware-PMU 1x -> 8x linear scaling gate
ZED_BENCH_REQUIRE_PMU=1 zedc bench --require-pmu --dot-assign --size 8192 --runs 5 zed/main.zed
```

## Canonical Output Parity

| `N` | Expected Output (`C == AOT == opt-release == opt-off == interp`) |
| ---: | :--- |
| `1024` | `bytes=1024 lines=16 words=172 chk=cddb31c5` |
| `8192` | `bytes=8192 lines=128 words=1376 chk=22113dc5` |
| `65536` | `bytes=65536 lines=1024 words=11008 chk=48c19dc5` |
