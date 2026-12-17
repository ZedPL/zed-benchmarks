# `parallel_shortcircuit_predicates` — Quantifiers, Fused Filters & `&&&`/`|||` Short-Circuit Suite

Apples-to-apples §9.5 benchmark exercising Zed's `.any`, `.all`, `.none`, `.find`, `.where`, `.whereMap`, and parallel temporal short-circuit boolean operators (`&&&` / `|||`) in both worst-case full-scan (`scan`) and early-hit `O(1)` short-circuit (`early`) modes against idiomatic naive C11 (`gcc -O3 -march=native`) sequential loops.

![parallel_shortcircuit_predicates Core-0 PMU Results](parallel_shortcircuit_predicates.svg)

## Headline Core-0 Hardware PMU Results (`ZED_BENCH_REQUIRE_PMU=1`, `N = 65,536`)

| Metric | C11 (`-O3 -march=native`) | Zed AOT (`zedc --opt release --strip`) | Ratio / Status |
| :--- | ---: | ---: | :--- |
| Output (`scan 65536`) | `hash=218651041` | `hash=218651041` | **Bit-for-bit 1:1** |
| Output (`early 65536`) | `hash=36342` | `hash=36342` | **Bit-for-bit 1:1** |
| Core-0 Insns (`scan 65536`) | `5,164,943` | `304,693,276` | `58.99x` |
| Core-0 Cycles (`scan 65536`) | `2,045,462` | `86,474,138` | `42.28x` (`3.52` IPC) |
| Core-0 Insns (`early 65536`) | `123,890` | `278,804` | `2.25x` |
| Core-0 Cycles (`early 65536`) | `352,736` | `508,843` | `1.44x` |
| Stripped ELF Size | `14.2 KB` (`14,520 B`) | `285.7 KB` (`292,576 B`) | **PASS** (`< 1 MB`, `0` debug/RPATH) |
| Zed `scan 1x -> 8x` (`8K -> 64K`) | — | `8.05x` | **PASS** (`<= 9.0x` preferred) |
| Zed `early 1x -> 8x` (`8K -> 64K`) | — | `1.01x` | **PASS `O(1)`** (`<= 1.5x`) |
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
