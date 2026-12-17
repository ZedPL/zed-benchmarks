# `bimap_and_queries` — Collection Quantifiers, Paired Total Maps & Query Combinators

Apples-to-apples §9.5 benchmark comparing idiomatic Zed against idiomatic naive C11 (`gcc -O3 -march=native`) on paired total-map BiMap roundtrips, collection quantifiers (`.any`, `.all`, `.none`), query combinators (`.where`, `.whereMap`), `.partition`, `.chunks`, `.windows`, and exhaustive symbol matching.

![bimap_and_queries Core-0 PMU Results](bimap_and_queries.svg)

## Headline Core-0 Hardware PMU Results (`ZED_BENCH_REQUIRE_PMU=1`, `N = 16,384`)

| Metric | C11 (`-O3 -march=native`) | Zed AOT (`zedc`) | Ratio / Status |
| :--- | ---: | ---: | :--- |
| Output Checksum | `34,833,811` | `34,833,811` | **Bit-for-bit 1:1** |
| Core-0 Instructions | `2,152,316` | `246,263,912` | `114.4x` (unfused `.where`/`.chunks` gap) |
| Core-0 Cycles | `1,259,874` | `71,472,835` | `56.7x` (`3.45` IPC) |
| Peak RSS | `768 KB` | `11,524 KB` | `15.0x` |
| Stripped Zed ELF | `16.4 KB` | `367.9 KB` | **PASS** (`< 1 MB`) |
| Zed `1x -> 8x` Scaling (`4K -> 32K`) | — | `8.13x` | **PASS** (`<= 9.0x` preferred) |
| Neg Controls (`quad` / `alloc`) | — | `46.11x` / `25.60x` | **REJECT** (`> 10.5x` hard cap) |

## Reproducing

```bash
make test
make bench
make neg
make chart
make clean
```
