# `parallel_shortcircuit_predicates` — Quantifiers, Fused Filters & `&&&`/`|||` Short-Circuit Suite

Apples-to-apples benchmark exercising Zed's short-circuit quantifiers, fused filter/map-filter reductions,
and parallel temporal short-circuit boolean operators (`&&&` / `|||`) in both worst-case full-scan (`scan`)
and early-hit `O(1)` short-circuit (`early`) modes against idiomatic C11
(`gcc -O3 -march=native -flto -ffp-contract=off -std=c11`) sequential loops.

![parallel_shortcircuit_predicates Core-0 PMU Results](parallel_shortcircuit_predicates.svg)

## Headline Core-0 Hardware PMU Results (`ZED_BENCH_REQUIRE_PMU=1`, `N = 65,536`)

| Metric | C11 (`-O3 -march=native -flto`) | Zed AOT (`zedc --opt release`) | Ratio / Status |
| :--- | ---: | ---: | :--- |
| Output (`scan 65536`) | `hash=218651041` | `hash=218651041` | **Bit-for-bit 1:1** |
| Output (`early 65536`) | `hash=36342` | `hash=36342` | **Bit-for-bit 1:1** |
| Core-0 Insns (`scan 65536`) | `5,287,726` | `4,016,505` | **0.76x (`1.32x` faster)** |
| Core-0 Cycles (`scan 65536`) | `1,995,508` | `1,555,048` | **0.78x (`1.28x` faster)** |
| Peak RSS (`scan 65536`) | `768 KB` | `260 KB` | **2.95x lower RSS** |
| Core-0 Insns (`early 65536`) | `124,315` | `239,285` | `1.92x` (startup; `2,294` kernel) |
| Stripped ELF Size | `14,520 B` (`14.2 KB`) | `227,616 B` (`222.3 KB`) | **PASS** (`< 1 MB`, `0` RPATH) |
| `zedc bench` `scan 8K->64K` | — | `7.972x` (`88 B -> 88 B`) | **PASS** (`<= 9.0x`, `live=0`) |
| `zedc bench` `early 8K->64K` | — | `1.000x` (`88 B -> 88 B`) | **PASS `O(1)`** (`<= 1.5x`) |
| Neg Controls (`quad` / `alloc`) | — | `44.22x` / `22.70x` | **REJECT** (`> 10.5x` hard cap) |
| 4-Way Parity (`--diff-interp`) | — | `diff-interp OK` | **PASS** (`ZED_RT_ASSERT_UNIQUE=1`) |

## Reproducing

```bash
make test
make bench
make neg
make chart
make clean
```
