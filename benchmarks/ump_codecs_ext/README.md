# Extended Multi-Stage Codec Benchmarks (`benchmarks/ump_codecs_ext/`)

Four additional realistic multi-stage codec and streaming pipelines comparing idiomatic modular Pure-Zed (`SyntaxMode::DotAssign`, separate composable stage functions with zero manual loop fusion) against idiomatic naive C11 (`cc -O2 -std=c11 -Wall -Wextra -Werror`, separate stage functions allocating and freeing intermediate heap buffers).

## Benchmarks

1. **`varint_protobuf_pipeline`** (`Bytes -> [int] -> [Metric] -> int`):
   - `build_raw_protobuf(n)` -> `decode_varints(Bytes) -> [int]` (variable-stride N-to-1 LEB128/7-bit varint decoder) -> `parse_pb_records([int]) -> [Metric]` -> `fold_sum([Metric], target_kind)` (`.where` + `.fold`).
   - Default `N = 4096` -> `n=4096 records=4096 matched=1024 sum=8364032`.
2. **`json_escape_stream`** (`Utf8String -> Utf8String -> [Utf8String] -> [int] -> int`):
   - `build_escaped_ndjson(n)` -> `unescape_json_strings(Utf8String) -> Utf8String` (variable-length `\\n`, `\\t`, `\\\"`, `\\\\` unescaper) -> `split_ndjson_lines(Utf8String) -> [Utf8String]` -> `parse_scores([Utf8String]) -> [int]` -> `fold_checksum([int]) -> int` (`.fold`).
   - Default `N = 4096` -> `n=4096 lines=4096 scores=4096 chk=676030033`.
3. **`base64_crc_frame`** (`Bytes -> Bytes -> [Packet] -> int`):
   - `build_base64_frames(n)` -> `decode_base64(Bytes) -> Bytes` (4-to-3 stateful Base64 decoder) -> `split_frames(Bytes) -> [Packet]` (CRC-8 checked 6-byte frame parser) -> `sum_payloads([Packet])` (`.where(p -> p.valid)` + `.fold`).
   - Default `N = 4096` -> `n=4096 packets=4096 valid=3276 sum=105958690`.
4. **`lz77_rle_pipeline`** (`Bytes -> Bytes -> [int] -> [int] -> (int, int, int)`):
   - `build_rle_deltas(n)` -> `rle_expand(Bytes) -> Bytes` (1-to-N run-length expander) -> `delta_decode(Bytes) -> [int]` (prefix-sum delta decoder) -> `transform_deltas([int])` (`.whereMap` dropping multiples of 4) -> `summarize_stream` (early-exit `.find` + `.any` + `.fold`).
   - Default `N = 4096` -> `n=4096 flag=1 wit=9004 sum=39809397`.

## Baseline vs. Naive C11 (`-O2`, Pinned Core 0, `zedc` `a44a62fa0`)

| Benchmark | Default `N` | C11 `-O2` (ms) | Zed `--opt off` (ms) | Zed `--opt release` (ms) | Rel / C11 | Stripped AOT ELF |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| `varint_protobuf_pipeline` | 4,096 | 2.640 | 12.039 | 10.719 | 4.06x | 239,392 B (233 KiB) |
| `json_escape_stream` | 4,096 | 4.067 | 92.783 | 89.304 | 21.96x | 231,144 B (225 KiB) |
| `base64_crc_frame` | 4,096 | 2.932 | 23.682 | 22.903 | 7.81x | 242,712 B (237 KiB) |
| `lz77_rle_pipeline` | 4,096 | 2.960 | 14.952 | 14.990 | 5.06x | 256,936 B (250 KiB) |

*All 4 stripped AOT ELF binaries are `< 1 MB` (`225–250 KiB`), have `0` `.debug_*` sections, `0` RPATH/RUNPATH entries, `0` compiler dynamic symbols, `100%` bit-for-bit parity across `C11 -O2 == Zed --opt off == Zed --opt release AOT == Zed JIT`, and `live_objects == 0`.*

## Core-0 Hardware-PMU `1x -> 8x` Scaling (`128 -> 1024`, `zedc bench --require-pmu`)

| Benchmark | Retired Instructions (`128 -> 1024`) | Work Ratio | Heap Bytes (`128 -> 1024`) | Bytes Ratio | Status |
| --- | ---: | ---: | ---: | ---: | --- |
| `bench_varint_protobuf_pipeline` | `1,028,369 -> 8,452,558` | 8.22x | `54,379 -> 415,984 B` | 7.65x | PASS (`<= 9.0x`) |
| `bench_json_escape_stream` | `11,105,912 -> 90,794,677` | 8.18x | `173,290 -> 1,296,625 B` | 7.48x | PASS (`<= 9.0x`) |
| `bench_base64_crc_frame` | `2,229,982 -> 18,896,740` | 8.47x | `88,936 -> 704,096 B` | 7.92x | PASS (`<= 9.0x`) |
| `bench_lz77_rle_pipeline` | `1,762,307 -> 12,575,734` | 7.14x | `69,923 -> 524,848 B` | 7.51x | PASS (`<= 9.0x`) |
| `bench_neg_quadratic` (`O(n^2)`) | `63.50x > 10.5x` | 63.50x | — | — | FAIL-CLOSED OK |

## Reproducing Locally

```bash
# Format & typecheck (1 file per call)
zedc fmt --check benchmarks/ump_codecs_ext/<name>/zed/main.zed
zedc check --deny-warnings --dot-assign benchmarks/ump_codecs_ext/<name>/zed/main.zed

# Build naive C11 baseline & stripped Zed AOT ELF
cc -O2 -std=c11 -Wall -Wextra -Werror benchmarks/ump_codecs_ext/<name>/c/main.c -o /tmp/<name>_c
zedc build --opt release --strip --no-dwarf --deny-warnings --dot-assign -o /tmp/<name>_zed benchmarks/ump_codecs_ext/<name>/zed/main.zed

# Hardware-PMU 1x -> 8x scaling on Core 0
ZED_BENCH_REQUIRE_PMU=1 taskset -c 0 zedc bench --require-pmu --dot-assign --size 128 --runs 5 benchmarks/ump_codecs_ext/<name>/zed/main.zed
```
