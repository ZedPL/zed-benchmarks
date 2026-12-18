# Grammar Text & Binary Codec Shootout (`benchmarks/codec_grammar_shootout`)

Apples-to-apples shootout benchmarking idiomatic pure-Zed declarative `struct ... grammar` parsers and
encoders against hand-written C11 (`gcc -O3 -march=native -std=c11`) across two text formats and two
fixed-layout binary wire protocols.

## Workloads

| ID | Format | Grammar Rule | `1x -> 8x` | Error Gate |
|---|---|---|---|---|
| `w1` | JSON stream | `JsonEvent` (text) | `2,048 -> 16,384` | Malformed `#syntaxError` |
| `w2` | CSV scan | `CsvRow` (text) | `2,048 -> 16,384` | Malformed `#syntaxError` |
| `w3` | HTTP/2 (9 B) | `Http2FrameHdr` (bytes) | `8,192 -> 65,536` | Truncated `#syntaxError` |
| `w4` | ZIP CD (46 B) | `ZipCdHdr` (bytes) | `4,096 -> 32,768` | Truncated `#syntaxError` |

Because `zedc` currently requires text and binary `struct ... grammar` rules to live in separate
compilation units (`E_USER_GRAMMAR_INVALID`), the pure-Zed suite is organized into two standalone
zero-dependency binaries (`zed/text_codecs.zed` for `w1`/`w2` and `zed/bin_codecs.zed` for `w3`/`w4`)
plus fail-closed negative controls (`zed/neg_controls.zed`).

## Build, Verify & Benchmark

```bash
make fmt-check          # Verify zedc fmt canonical style (0 drift)
make check              # Type-check with --deny-warnings --dot-assign (0 warnings)
make test               # Exact bit-for-bit C11 vs Zed parity (--test and full 8x)
make bench              # Core-0 hardware-PMU head-to-head (C11 vs Zed)
make scale              # Core-0 hardware-PMU 1x -> 8x scaling check
make neg                # Fail-closed negative controls (quad & alloc > 10.5x)
```

To prevent `gcc -O3` from dead-store eliminating or store-to-load folding the serialized wire buffer
between encode and decode, `c/codec_grammar_shootout.c` places a zero-instruction compiler barrier
(`wire_barrier`) between serialization and deserialization on all four workloads.

## Verified Parity Outputs (`--test`, `N=128`)

Both C11 and Pure Zed (including `zedc run --dot-assign --diff-interp` 4-way differential parity and
`ZED_RT_ASSERT_UNIQUE=1`) produce identical output:

```text
w1_json n=128 valid=128 sum=275280 err_ok=1 hash=992317022
w2_csv n=128 rev=2195794 eng=685142 min=25 max=1033 err_ok=1 hash=972534854
w3_h2 n=128 valid=124 bytes=13096928 err_ok=1 hash=782183072
w4_zip n=128 valid=124 comp=3093176 uncomp=4308320 err_ok=1 hash=851380778
```

## Binary & Port Hygiene (`zedc check-exe` & `zedc ports`)

| Binary | ELF Size | Compiler Syms | RPATHs | Ports (`leaks=0`) | `diff-interp` |
|---|---:|---:|---:|---|---|
| `text_codecs_zed` | `619,752 B` | `0` | `0` | `1` (`stdout`) | `PASS` (4-way) |
| `bin_codecs_zed` | `470,088 B` | `0` | `0` | `1` (`stdout`) | `PASS` (4-way) |
| `neg_controls` | `256,600 B` | `0` | `0` | `1` (`stdout`) | N/A |

## Core-0 Hardware-PMU Results (3-Run Median, `ZED_BENCH_REQUIRE_PMU=1`)

### Head-to-Head at `8x` Scale (C11 `-O3 -march=native` vs. Pure Zed)

| Work | `N` | C11 Insn | Zed Insn | Insn x | C11 Cyc | Zed Cyc | Cyc x | IPC | RSS |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| `w1` | 16,384 | 30,766,159 | 318,712,258 | 10.36x | 6,743,983 | 94,441,461 | 14.00x | 3.37 | 412 KB |
| `w2` | 16,384 | 33,014,226 | 320,204,963 | 9.70x | 6,514,781 | 95,016,548 | 14.58x | 3.37 | 512 KB |
| `w3` | 65,536 | 6,346,294 | 395,096,985 | 62.26x | 3,166,336 | 99,647,423 | 31.47x | 3.96 | 524 KB |
| `w4` | 32,768 | 2,799,682 | 572,739,412 | 204.57x | 1,640,379 | 145,365,266 | 88.62x | 3.94 | 564 KB |

### Linear Scaling Gate (`1x -> 8x`, Cap `< 10.5x`) & Negative Controls (`> 10.5x`)

| Workload | Scale (`1x -> 8x`) | `1x` Insn | `8x` Insn | Insn x | Cyc x | Gate |
|---|---|---:|---:|---:|---:|---|
| Zed `w1` JSON | `2,048 -> 16,384` | 36,884,920 | 318,712,258 | 8.64x | 8.32x | PASS |
| Zed `w2` CSV | `2,048 -> 16,384` | 37,188,004 | 320,204,963 | 8.61x | 8.27x | PASS |
| Zed `w3` HTTP/2 | `8,192 -> 65,536` | 49,620,432 | 395,096,985 | 7.96x | 7.69x | PASS |
| Zed `w4` ZIP CD | `4,096 -> 32,768` | 71,848,149 | 572,739,412 | 7.97x | 7.77x | PASS |
| Neg `quad` | `64 -> 512` | 707,279 | 32,251,362 | 45.60x | 10.48x | REJECTED_OK |
| Neg `alloc` | `32 -> 256` | 461,746 | 10,969,139 | 23.76x | 4.65x | REJECTED_OK |

## Key Findings

1. **Strict linear scaling with constant memory**: Every declarative grammar codec scales linearly
   (`7.96x–8.64x` instructions on an `8x` input increase; `w1`/`w2` are `8.6x` because decimal record
   IDs widen from 4 to 5 digits) while holding peak RSS flat at `412–564 KB` under
   `ZED_RT_ASSERT_UNIQUE=1`.
2. **Text grammar competitiveness**: Declarative `JsonEvent` and `CsvRow` grammars run within
   `9.7x–10.4x` retired instructions of hand-written C11 pointer scanning while providing full UTF-8
   validation and structured `#syntaxError` handling.
3. **Binary grammar optimization headroom**: Fixed-layout binary grammars (`Http2FrameHdr`,
   `ZipCdHdr`) execute cleanly at `3.94–3.96` IPC and `7.96x–7.97x` scaling, with a clear `62x–205x`
   instruction gap vs. C11 stack-buffer shifts/loads—providing an actionable baseline for future
   `zedc` unboxed fixed-width binary codec codegen.
