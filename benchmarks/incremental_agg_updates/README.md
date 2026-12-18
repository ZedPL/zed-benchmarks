# `incremental_agg_updates`

High-frequency streaming delta updates to grouped keyed aggregates over `N` deterministic events,
comparing idiomatic C11 (`gcc -O3 -march=native -flto -ffp-contract=off -std=c11`) against idiomatic
pure Zed (`zedc build --dot-assign --deny-warnings --strip --opt release`).

## Workload Specification

Each event `idx` in `0..N` is generated deterministically from two steps of a 31-bit LCG
(`SEED = 987654321`, `MUL = 1103515245`, `INC = 12345`, `MASK = 2^31 - 1`) and updates an
open-addressed linear-probing hash table of `TABLE_SIZE = 8192` slots (`MAX_GROUPS = 4096` active
keys, 50% max load factor):

- **Key skew:** 75% hot keys (`1..=256`) and 25% full-range keys (`1..=4096`), hashed via
  `(key * 2654435761) & 8191` with linear probing.
- **Operations:**
  - **`ADD` (~87.5% of events, or first sight of any key):** Increments `count`, adds signed
    `delta = val - 2048` (`val in 0..=4095`) to `sum`, updates `min` and `max`, and updates the
    Q8 fixed-point EWMA (`ewma = (ewma * 7 + val * 256) >> 3`, initialized to `val * 256`).
  - **`ADJUST` (~12.5% of events on existing keys):** Keeps `count`, `min`, and `max` unchanged,
    adds `adj = (val >> 2) - 512` to `sum`, and updates `ewma = (ewma * 15 + val * 256) >> 4`.
- **Periodic snapshots:** Every 64 events (`(idx & 63) == 63`), the updated group's state
  `(key, count, |sum|, sign(sum), min, max, ewma)` is folded into a running 31-bit checksum.
- **Final reduction:** After all `N` events, all 8,192 slots are scanned in canonical slot order
  to compute `groups`, total `count`, total `sum`, and the final 31-bit `checksum`.

In Zed, the hash table uses a 3-array Perceus `RC == 1` layout (`meta`, `counts`, `sums`) where
`meta` bit-packs `key:13 | min_v:12 | max_v:12 | ewma:20` into a single 57-bit bounded integer word,
combined with a probe-0 fast path and bounded collision loop for unboxed `i64` execution.

## Build & Run

```bash
# C11 baseline (idiomatic C11)
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -Wall -Wextra -Werror \
  incremental_agg_updates.c -o incremental_agg_updates_c
./incremental_agg_updates_c 4096

# Zed (canonical format, strict static check, zero external ports, stripped AOT ELF)
zedc fmt --check incremental_agg_updates.zed
zedc check --deny-warnings --dot-assign incremental_agg_updates.zed
zedc ports incremental_agg_updates.zed
zedc build --dot-assign --deny-warnings --strip --opt release \
  -o incremental_agg_updates_zed incremental_agg_updates.zed
zedc check-exe --dot-assign incremental_agg_updates_zed incremental_agg_updates.zed
ZED_RT_ASSERT_UNIQUE=1 ./incremental_agg_updates_zed 4096

# 4-way parity (interpreter vs --opt off vs --opt release vs stripped AOT ELF)
zedc run --dot-assign --diff-interp incremental_agg_updates.zed -- 4096
```

## Exact Cross-Language Parity Checksums

| `N` | Canonical `stdout` (Bit-for-Bit Identical Across C11 & Zed) |
| ---: | :--- |
| `64` | `events=64 groups=63 count=64 sum=848 checksum=1890942697` |
| `512` | `events=512 groups=498 count=511 sum=9609 checksum=995630636` |
| `4096` | `events=4096 groups=2180 count=3647 sum=-60615 checksum=1687014927` |
| `50000` | `events=50000 groups=4096 count=43813 sum=66207 checksum=85399008` |
| `400000` | `events=400000 groups=4096 count=350063 sum=-323235 checksum=251781478` |

## Hardware-PMU `1x -> 8x` Scaling & Measurements

Measured on Core 0 via Linux `perf_event_open` (`taskset -c 0 ZED_BENCH_REQUIRE_PMU=1`,
`ZED_RT_ASSERT_UNIQUE=1`, median of 3 runs):

| Variant | ELF | `50k` Insns | `400k` Insns | `8x/1x` | `400k` Cycles | `400k` RSS |
| :--- | ---: | ---: | ---: | ---: | ---: | ---: |
| C11 `-O3` | 16,224 B | 3,268,565 | 24,011,643 | `7.35x` | 6,915,408 | 384 KiB |
| Zed BEFORE (6-array) | 180,256 B | 21,880,879 | 145,346,143 | `6.64x` | 25,081,381 | 788 KiB |
| Zed AFTER (3-array) | 171,688 B | 12,341,926 | 82,595,906 | `6.69x` | 14,522,935 | 424 KiB |

Packing `(key, min, max, ewma)` into a 57-bit `MetaWord` with a probe-0 fast path and bounded
collision loop cuts retired instructions by `1.76x` (`145.3M -> 82.6M`), cycles by `1.73x`, and
peak RSS by `46.2%` (`788 KiB -> 424 KiB`, near C11's `384 KiB`) while maintaining `O(n)`
scaling (`6.69x` for `8x` input, well below the `9.0x` preferred cap) and `ZED_RT_ASSERT_UNIQUE=1`.
