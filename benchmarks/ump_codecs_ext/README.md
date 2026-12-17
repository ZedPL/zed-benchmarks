# Extended Multi-Stage Codec Benchmarks (`benchmarks/ump_codecs_ext/`)

Four additional realistic multi-stage codec and streaming pipelines comparing idiomatic modular Pure-Zed (`SyntaxMode::DotAssign`, separate composable stage functions with zero manual loop fusion) against idiomatic naive C11 (`gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -Wall -Wextra -Werror`, separate stage functions allocating and freeing intermediate heap buffers).

## Benchmarks

1. **`varint_protobuf_pipeline`** (`Bytes -> [int] -> [Metric] -> int`):
   - `build_raw_protobuf(n)` -> `decode_varints(Bytes) -> [int]` (variable-stride N-to-1 LEB128/7-bit varint decoder) -> `parse_pb_records([int]) -> [Metric]` -> `fold_sum([Metric], target_kind)` (`.where` + `.fold`).
   - Default `N = 4096` -> `n=4096 records=4096 matched=1024 sum=8364032`.
2. **`json_escape_stream`** (`Utf8String -> Utf8String -> [Utf8String] -> [int] -> int`):
   - `build_escaped_ndjson(n)` -> `unescape_json_strings(Utf8String) -> Utf8String` (variable-length `\n`, `\t`, `\"`, `\\` unescaper) -> `split_ndjson_lines(Utf8String) -> [Utf8String]` -> `parse_scores([Utf8String]) -> [int]` -> `fold_checksum([int]) -> int` (`.fold`).
   - Default `N = 4096` -> `n=4096 lines=4096 scores=4096 chk=676030033`.
3. **`base64_crc_frame`** (`Bytes -> Bytes -> [Packet] -> int`):
   - `build_base64_frames(n)` -> `decode_base64(Bytes) -> Bytes` (4-to-3 stateful Base64 decoder) -> `split_frames(Bytes) -> [Packet]` (CRC-8 checked 6-byte frame parser) -> `sum_payloads([Packet])` (`.where(p -> p.valid)` + `.fold`).
   - Default `N = 4096` -> `n=4096 packets=4096 valid=3276 sum=105958690`.
4. **`lz77_rle_pipeline`** (`Bytes -> Bytes -> [int] -> [int] -> (int, int, int)`):
   - `build_rle_deltas(n)` -> `rle_expand(Bytes) -> Bytes` (1-to-N run-length expander) -> `delta_decode(Bytes) -> [int]` (prefix-sum delta decoder) -> `transform_deltas([int])` (`.whereMap` dropping multiples of 4) -> `summarize_stream` (early-exit `.find` + `.any` + `.fold`).
   - Default `N = 4096` -> `n=4096 flag=1 wit=9004 sum=39809397`.

## Core-0 Measurements vs. Naive C11 (`-O3 -march=native -flto`, `zedc` `824efb6b9`)

| Benchmark | Default `N` | C11 `-O3` (ms) | Zed `--opt off` (ms) | Zed `--opt release` (ms) | Rel / Off | Rel / C11 | Stripped AOT ELF |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `varint_protobuf_pipeline` | 4,096 | 1.433 | 6.221 | 4.944 | 0.795x | 3.45x | 301,344 B (294 KiB) |
| `json_escape_stream` | 4,096 | 1.855 | 38.904 | 37.667 | 0.968x | 20.31x | 293,152 B (286 KiB) |
| `base64_crc_frame` | 4,096 | 1.619 | 11.163 | 9.582 | 0.858x | 5.92x | 301,344 B (294 KiB) |
| `lz77_rle_pipeline` | 4,096 | 1.404 | 7.238 | 6.961 | 0.962x | 4.96x | 317,728 B (310 KiB) |

*All 4 stripped AOT ELF binaries are `< 1 MB` (`286–310 KiB`), have `0` `.debug_*` sections, `0` RPATH/RUNPATH entries, `0` compiler dynamic symbols, `100%` 4-way bit-for-bit parity (`C11 -O3 == Zed JIT == Zed --opt off == Zed --opt release`), and `live_objects == 0` with `ZED_RT_ASSERT_UNIQUE=1`.*

## Core-0 Hardware-PMU `1x -> 8x` Scaling (`zedc bench --require-pmu`)

| Benchmark | Sizes (`1x -> 8x`) | Retired Instructions | Work Ratio | Heap Bytes | Bytes Ratio | Status |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| `bench_varint_protobuf_pipeline` | `512 -> 4096` | `3,925,731 -> 32,460,209` | 8.27x | `199,741 -> 1,605,134 B` | 8.04x | PASS |
| `bench_json_escape_stream` | `512 -> 4096` | `41,908,771 -> 344,422,987` | 8.22x | `656,101 -> 5,144,702 B` | 7.84x | PASS |
| `bench_base64_crc_frame` | `512 -> 4096` | `8,359,323 -> 70,221,914` | 8.40x | `321,888 -> 2,693,784 B` | 8.37x | PASS |
| `bench_lz77_rle_pipeline` | `512 -> 4096` | `5,979,984 -> 46,317,544` | 7.75x | `255,049 -> 2,035,590 B` | 7.98x | PASS |
| `bench_neg_quadratic` (`O(n^2)`) | `128 -> 1024` | `63.50x > 10.5x` | 63.50x | — | — | FAIL-CLOSED OK |

## Reproducing Locally

```bash
# Format & typecheck (1 file per call)
zedc fmt --check benchmarks/ump_codecs_ext/<name>/zed/main.zed
zedc check --deny-warnings --dot-assign benchmarks/ump_codecs_ext/<name>/zed/main.zed

# Build naive C11 baseline & stripped Zed AOT ELF
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -Wall -Wextra -Werror benchmarks/ump_codecs_ext/<name>/c/main.c -lm -o /tmp/<name>_c
zedc build --opt release --strip --no-dwarf --dot-assign -o /tmp/<name>_zed benchmarks/ump_codecs_ext/<name>/zed/main.zed

# Hardware-PMU 1x -> 8x scaling on Core 0
ZED_BENCH_REQUIRE_PMU=1 taskset -c 0 zedc bench --require-pmu --dot-assign --size 512 --runs 5 benchmarks/ump_codecs_ext/<name>/zed/main.zed
```
