# UMP-8E Multi-Stage Codec & Universal Carrier Benchmarks (`benchmarks/ump_codecs/`)

Four realistic multi-stage codec and multi-carrier streaming benchmarks comparing idiomatic modular Pure-Zed (`SyntaxMode::DotAssign`, separate composable stage functions with zero manual loop fusion) against idiomatic naive C11 (`gcc -O3 -march=native -flto -ffp-contract=off -std=c11`, separate stage functions with intermediate heap buffers).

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

## Core-0 Measurements vs. Naive C11 (`-O3 -march=native -flto`, `zedc` `824efb6b9`)

| Benchmark | Default `N` | C11 `-O3` (ms) | Zed `--opt off` (ms) | Zed `--opt release` (ms) | Rel / Off | Rel / C11 | Stripped AOT ELF |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `hex_tlv_pipeline` | 4,096 | 1.390 | 10.615 | 9.712 | 0.915x | 6.99x | 305,440 B (298 KiB) |
| `rle_csv_structured` | 4,096 | 1.507 | 13.593 | 12.380 | 0.911x | 8.21x | 293,152 B (286 KiB) |
| `utf8_rope_tokenize` | 4,096 | 1.845 | 6.662 | 6.802 | 1.021x | 3.69x | 301,344 B (294 KiB) |
| `stream_multi_stage_decoder` | 16,384 | 1.453 | 15.712 | 15.084 | 0.960x | 10.38x | 309,536 B (302 KiB) |

*All 4 stripped AOT ELF binaries have `< 1 MB` size, `0` `.debug_*` sections, `0` RPATH/RUNPATH entries, `0` compiler symbols, `100%` 4-way bit-identical parity (`C11 -O3 == Zed JIT == Zed --opt off == Zed --opt release`), and `live_objects == 0` with `ZED_RT_ASSERT_UNIQUE=1`.*

## Core-0 Hardware-PMU `1x -> 8x` Scaling (`zedc bench --require-pmu`)

| Benchmark | Sizes (`1x -> 8x`) | Retired Instructions | Work Ratio | Heap Bytes | Bytes Ratio | Status |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| `bench_hex_tlv_pipeline` | `512 -> 4096` | `7,841,989 -> 64,228,172` | 8.19x | `329,712 -> 2,705,040 B` | 8.20x | PASS |
| `bench_rle_csv_structured` | `512 -> 4096` | `10,796,029 -> 89,937,899` | 8.33x | `1,136,541 -> 9,406,124 B` | 8.28x | PASS |
| `bench_utf8_rope_tokenize` | `512 -> 4096` | `4,696,646 -> 38,966,301` | 8.30x | `441,598 -> 3,640,601 B` | 8.24x | PASS |
| `bench_stream_multi_stage_decoder` | `2048 -> 16384` | `12,886,817 -> 107,009,639` | 8.30x | `709,488 -> 5,671,080 B` | 7.99x | PASS |
| `bench_neg_quadratic` (`O(n^2)`) | `128 -> 1024` | `63.50x > 10.5x` | 63.50x | — | — | FAIL-CLOSED OK |

## Reproducing Locally

```bash
# Format & typecheck (1 file per call)
zedc fmt --check benchmarks/ump_codecs/<name>/zed/main.zed
zedc check --deny-warnings --dot-assign benchmarks/ump_codecs/<name>/zed/main.zed

# Build naive C11 baseline & stripped Zed AOT ELF
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -Wall -Wextra -Werror benchmarks/ump_codecs/<name>/c/main.c -lm -o /tmp/<name>_c
zedc build --opt release --strip --no-dwarf --dot-assign -o /tmp/<name>_zed benchmarks/ump_codecs/<name>/zed/main.zed

# Hardware-PMU 1x -> 8x scaling on Core 0
ZED_BENCH_REQUIRE_PMU=1 taskset -c 0 zedc bench --require-pmu --dot-assign --size 512 --runs 5 benchmarks/ump_codecs/<name>/zed/main.zed
```
