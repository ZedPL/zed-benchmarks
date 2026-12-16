# `incremental_agg_updates`

High-frequency streaming delta updates to grouped keyed aggregates over `N` deterministic events, comparing idiomatic C (`gcc -O3 -march=native -flto`) against idiomatic Zed (`zedc build --dot-assign --strip --opt release`).

## Workload Specification

Each event `idx` in `0..N` is generated deterministically from a 31-bit LCG (`SEED = 987654321`, `MUL = 1103515245`, `INC = 12345`, `MASK = 2^31 - 1`) and updates an open-addressed linear-probing hash table of `TABLE_SIZE = 8192` slots (`MAX_GROUPS = 4096` active keys, 50% max load factor):

- **Operations:**
  - **Insert / Accumulate (~87.5% of events):** Maps a 1-based group key (`1..=4096`) to its slot and incrementally updates `count`, `sum`, `min`, `max`, and an integer EWMA (`ewma = (ewma * 3 + delta) / 4`).
  - **Delete / Retract (~12.5% of events):** Retracts a single unit from an existing group (decrementing `count`, subtracting the average delta from `sum`, and updating `ewma`), or clears the slot via backward-shift deletion when `count` reaches `0`.
- **Periodic checkpointing:** Every 1,024 events, the current group's aggregate state is folded into a running 31-bit streaming checksum.
- **Final reduction:** After all `N` events, all 8,192 slots are scanned in canonical slot order to compute `groups`, total `count`, total `sum`, and the final 31-bit `checksum`.

In Zed, the hash table stores parallel column arrays (`keys`, `counts`, `sums`, `mins`, `maxs`, `ewmas`) updated in place via Perceus `RC == 1` unique-owner reuse.

## Build & Run

```bash
# C baseline (idiomatic C11)
gcc -O3 -march=native -flto -Wall -Wextra -Werror \
  incremental_agg_updates.c -o incremental_agg_updates_c
./incremental_agg_updates_c 4096

# Zed (canonical format, strict static check, zero external ports, stripped AOT ELF)
zedc fmt --check incremental_agg_updates.zed
zedc check --deny-warnings --dot-assign incremental_agg_updates.zed
zedc ports incremental_agg_updates.zed
zedc build --dot-assign --deny-warnings --strip --opt release \
  -o incremental_agg_updates_zed incremental_agg_updates.zed
zedc check-exe --dot-assign incremental_agg_updates_zed incremental_agg_updates.zed
./incremental_agg_updates_zed 4096

# 4-way parity (interpreter vs --opt off vs --opt release vs stripped AOT ELF)
zedc run --dot-assign --diff-interp incremental_agg_updates.zed -- 4096
```

## Exact Cross-Language Parity Checksums

| `N` | Canonical `stdout` (Bit-for-Bit Identical Across C & Zed) |
| ---: | :--- |
| `64` | `events=64 groups=63 count=64 sum=848 checksum=1890942697` |
| `512` | `events=512 groups=498 count=511 sum=9609 checksum=995630636` |
| `4096` | `events=4096 groups=2180 count=3647 sum=-60615 checksum=1687014927` |
| `50000` | `events=50000 groups=4096 count=43813 sum=66207 checksum=85399008` |
| `400000` | `events=400000 groups=4096 count=350063 sum=-323235 checksum=251781478` |

## Hardware-PMU `1x -> 8x` Scaling & Measurements

Measured via Linux `perf_event_open` (`PERF_COUNT_HW_INSTRUCTIONS`, median of 3 runs, `ZED_BENCH_REQUIRE_PMU=1`):

| Implementation | Stripped ELF | `N = 50,000` Wall / Insns / RSS | `N = 400,000` Wall / Insns / RSS | `8x / 1x` Insns |
| :--- | ---: | :--- | :--- | ---: |
| C (`gcc -O3 -march=native -flto`) | 14,520 B | 9.0 ms / 3,266,862 / 384 KiB | 16.8 ms / 24,009,937 / 384 KiB | `7.3495x` |
| Zed (`zedc --strip --opt release`) | 309,512 B | 1,428.3 ms / 3,584,723,661 / 1,696 KiB | 9,944.1 ms / 28,217,699,121 / 1,708 KiB | `7.8717x` |

Zed's retired instruction count scales at `7.8717x` for an 8x increase in event volume (cleanly `O(n)`, well under the `<= 9.0x` preferred cap) while peak RSS remains flat (~1.7 MiB), confirming `O(1)` working memory via Perceus `RC == 1` in-place array reuse.
