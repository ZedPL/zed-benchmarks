# UMP-8E Multi-Stage Codec & Universal Carrier Benchmarks (`benchmarks/ump_codecs/`)

Four realistic multi-stage codec and multi-carrier streaming benchmarks comparing idiomatic modular Pure-Zed (`SyntaxMode::DotAssign`, separate composable stage functions with zero manual loop fusion) against idiomatic naive C11 (`cc -O2 -std=c11`, separate stage functions with intermediate heap buffers).

## Benchmarks

1. **`hex_tlv_pipeline`** (`Bytes -> Bytes -> [Frame] -> int`):
   - `build_raw_hex(n)` -> `decode_hex(Bytes) -> Bytes` (2-to-1) -> `parse_tlv_frames(Bytes) -> [Frame]` (N-to-1) -> `sum_matching_frames([Frame], tag)` (`.where` + `.fold`).
   - Default `N = 4096` -> `n=4096 frames=4096 matched=1024 sum=32913408`.
2. **`rle_csv_structured`** (`Bytes -> Bytes -> [Row] -> Map -> int`):
   - `build_rle_csv(n)` -> `rle_expand(Bytes) -> Bytes` (1-to-N) -> `bytes_to_records(Bytes) -> [Row]` -> `filter_active_rows([Row])` (`.where`) -> `fold_revenue` (`.fold`).
   - Default `N = 4096` -> `n=4096 rows=4096 active=2730 rev=98578945`.
3. **`utf8_rope_tokenize`** (`Utf8String -> Utf8String -> [Utf8String] -> Map -> (int, int)`):
   - `build_raw_text(n)` -> `normalize_text` (`.trim().lower() ++ ",end00"`) -> `tokenize_csv` (`.split(",")` + trim) -> `filter_tokens` (`.where`) -> `checksum_tokens` (32-bit FNV-1a `.fold`).
   - Default `N = 4096` -> `n=4096 kept=2049 chk=d2799860`.
4. **`stream_multi_stage_decoder`** (`[int] -> Map -> Map -> (int, int, int)`):
   - `generate_packets(n)` -> `filter_valid` (`.where`) -> `decode_payloads` (`.whereMap` with `#none` drops) -> `consume_stream` (`.find`, `.any`, `.all`, `.fold`).
   - Default `N = 16384` -> `n=16384 flags=3 wit=6325 sum=31044081`.

## BEFORE-UMP-8 Baseline vs. Naive C11 (`-O2`, Pinned Core 0)

| Benchmark | Default `N` | C11 `-O2` (ms) | Zed `--opt off` (ms) | Zed `--opt release` (ms) | Rel / C11 | Stripped AOT ELF |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| `hex_tlv_pipeline` | 4,096 | 4.099 | 21.148 | 22.154 | 5.40x | 272,672 B (266 KiB) |
| `rle_csv_structured` | 4,096 | 3.625 | 28.727 | 46.458 | 12.81x | 260,384 B (254 KiB) |
| `utf8_rope_tokenize` | 4,096 | 4.240 | 17.151 | 24.746 | 5.84x | 268,576 B (262 KiB) |
| `stream_multi_stage_decoder` | 16,384 | 5.562 | 15.196 | 39.132 | 7.04x | 280,864 B (274 KiB) |

*All 4 stripped AOT ELF binaries have `< 1 MB` size, `0` `.debug_*` sections, `0` RPATH/RUNPATH entries, `0` compiler symbols, and `live_objects == 0` under JIT.*

## Core-0 Hardware-PMU `1x -> 8x` Scaling (`128 -> 1024`, `zedc bench --require-pmu`)

| Benchmark | Retired Instructions (`128 -> 1024`) | Work Ratio | Heap Bytes (`128 -> 1024`) | Bytes Ratio | Status |
| --- | ---: | ---: | ---: | ---: | --- |
| `bench_hex_tlv_pipeline` | `2,055,378 -> 16,827,908` | 8.19x | `80,368 -> 664,064 B` | 8.26x | PASS |
| `bench_rle_csv_structured` | `2,694,189 -> 23,541,458` | 8.74x | `242,752 -> 2,309,338 B` | 9.51x | PASS (hard-cap) |
| `bench_utf8_rope_tokenize` | `1,202,012 -> 10,163,036` | 8.46x | `103,644 -> 900,902 B` | 8.69x | PASS |
| `bench_stream_multi_stage_decoder` | `837,926 -> 6,507,437` | 7.77x | `45,352 -> 355,112 B` | 7.83x | PASS |
| `bench_neg_quadratic` (`O(n^2)`) | `63.38x > 10.5x` | 63.38x | — | — | FAIL-CLOSED OK |

## Reproducing Locally

```bash
# Format & typecheck (1 file per call)
zedc fmt --check benchmarks/ump_codecs/<name>/zed/main.zed
zedc check --deny-warnings --dot-assign benchmarks/ump_codecs/<name>/zed/main.zed

# Build naive C11 baseline & stripped Zed AOT ELF
cc -O2 -std=c11 -Wall -Wextra -Werror benchmarks/ump_codecs/<name>/c/main.c -o /tmp/<name>_c
zedc build --opt release --strip --no-dwarf --dot-assign -o /tmp/<name>_zed benchmarks/ump_codecs/<name>/zed/main.zed

# Hardware-PMU 1x -> 8x scaling on Core 0
ZED_BENCH_REQUIRE_PMU=1 taskset -c 0 zedc bench --require-pmu --dot-assign --size 128 --runs 5 benchmarks/ump_codecs/<name>/zed/main.zed
```
