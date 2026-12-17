# `text_rope_utf8_pipeline` — Multi-Stage UTF-8 Rope Trim/Filter/Split/Word-Count/Join/Slice Pipeline

Apples-to-apples §9.5 benchmark comparing a 5-stage pure-Zed UTF-8 text processing pipeline (`.trim` -> `.split(" ")` -> `.where` word count/filter -> UTF-8 codepoint `.slice(0, 4)` -> rope `++` join with `"-"` -> byte checksum) over deterministic mixed ASCII + 2-byte/3-byte UTF-8 corpora against an idiomatic naive C11 (`gcc -O3 -march=native`) `malloc`/buffer string pipeline.

![text_rope_utf8_pipeline Core-0 PMU Results](text_rope_utf8_pipeline.svg)

## Headline Core-0 Hardware PMU Results (`ZED_BENCH_REQUIRE_PMU=1`, `N = 8,192`)

| Metric | C11 (`-O3 -march=native`) | Zed AOT (`zedc --opt release --strip`) | Ratio / Status |
| :--- | ---: | ---: | :--- |
| Output (`N = 8,192`) | `words=24576 bytes=139264 hash=25190950` | `words=24576 bytes=139264 hash=25190950` | **Bit-for-bit 1:1** |
| Core-0 Instructions | `29,007,091` | `420,221,111` | `14.49x` |
| Core-0 Cycles | `7,938,485` | `133,231,997` | `16.78x` (`3.15` IPC) |
| Peak RSS (`1K -> 8K`) | `0 KB` | `256 KB -> 176 KB` | **Zero leaks (`ZED_RT_ASSERT_UNIQUE=1`)** |
| Stripped ELF Size | `14.3 KB` (`14,624 B`) | `239.1 KB` (`244,864 B`) | **PASS** (`< 1 MB`, `0` debug/RPATH) |
| Zed `1x -> 8x` Scaling (`1K -> 8K`) | — | `7.97x` | **PASS** (`<= 9.0x` preferred) |
| Neg Controls (`quad` / `alloc`) | — | `46.10x` / `24.28x` | **REJECT** (`> 10.5x` hard cap) |
| 4-Way Parity (`--diff-interp`) | — | `diff-interp OK` | **PASS** (`ZED_RT_ASSERT_UNIQUE=1`) |

## Reproducing

```bash
make test
make bench
make neg
make chart
make clean
```
