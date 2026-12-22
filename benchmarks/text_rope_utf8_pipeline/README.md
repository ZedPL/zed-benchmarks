# `text_rope_utf8_pipeline` — Multi-Stage UTF-8 Pipeline

Apples-to-apples benchmark comparing a 5-stage pure-Zed UTF-8 text processing pipeline (trim ->
space split -> UTF-8 codepoint count/filter `>= 3` -> 4-codepoint UTF-8 prefix slice -> `"-"` join
-> 31-bit polynomial byte digest) over deterministic mixed ASCII + 2-byte/3-byte UTF-8 corpora
against an idiomatic C11 (`gcc -O3 -march=native -flto -ffp-contract=off -std=c11`) buffer pipeline.

![text_rope_utf8_pipeline Core-0 PMU Results](text_rope_utf8_pipeline.svg)

## Headline Core-0 Hardware PMU Results (`ZED_BENCH_REQUIRE_PMU=1`, `N = 8,192`)

| Metric | C11 (`-O3 -flto`) | Zed AOT (`--strip`) | Ratio / Status |
| :--- | ---: | ---: | :--- |
| Output (`N = 8,192`) | `hash=25190950` | `hash=25190950` | **Bit-for-bit 1:1** |
| Core-0 Instructions | `29,044,592` | `24,820,622` | **0.85x** (`1.17x` fewer) |
| Core-0 Cycles | `7,311,166` | `4,821,175` | **0.66x** (`1.52x` fewer) |
| Core-0 Wall Time | `4.687 ms` | `4.140 ms` | **0.88x** (`1.13x` faster) |
| Core-0 IPC / RSS | `3.97` / `0 KB` | `5.15` / `288 KB` | **0 leaks (`ASSERT_UNIQUE`)** |
| Stripped ELF Size | `14.3 KB` (`14,624 B`) | `266.5 KB` (`272,864 B`) | **PASS** (`< 1 MB`, `0` RPATH) |
| Zed `1x -> 8x` Scaling | — | `7.49x` (`1K -> 8K`) | **PASS** (`<= 9.0x` pref) |
| Neg (`quad` / `alloc`) | — | `45.51x` / `26.13x` | **REJECT** (`> 10.5x` cap) |
| 4-Way Parity | — | `diff-interp OK` | **PASS** (`ASSERT_UNIQUE=1`) |

## Reproducing

```bash
make test
make bench
make neg
make chart
make clean
```
