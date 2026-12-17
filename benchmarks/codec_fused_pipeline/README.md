# `codec_fused_pipeline` — 4-Stage LEB128 Binary Packet Decode-Validate-Filter-Aggregate

Apples-to-apples §9.5 benchmark comparing a fused single-pass Zed telemetry pipeline (`0 B` inter-stage heap allocations) against an idiomatic 4-stage C11 (`gcc -O3 -march=native`) pipeline (`4.59 MB` intermediate stage buffers at `N = 65,536`).

![codec_fused_pipeline Core-0 PMU Results](codec_fused_pipeline.svg)

## Headline Core-0 Hardware PMU Results (`ZED_BENCH_REQUIRE_PMU=1`, `N = 65,536`)

| Metric | C11 (`-O3 -march=native`) | Zed AOT (`zedc`) | Ratio / Status |
| :--- | ---: | ---: | :--- |
| Output Hash | `576,476,075` | `576,476,075` | **Bit-for-bit 1:1** |
| Inter-Stage Heap | `4,587,520 B` | `0 B` (fused) | **100% eliminated** |
| Core-0 Instructions | `10,799,350` | `90,973,520` | `8.42x` |
| Core-0 Cycles | `3,905,351` | `17,191,562` | `4.40x` (`5.29` IPC) |
| Peak RSS | `4,096 KB` | `4,504 KB` | `1.10x` |
| Stripped Zed ELF | `16.3 KB` | `276.5 KB` | **PASS** (`< 1 MB`) |
| Zed `1x -> 8x` Scaling (`8K -> 64K`) | — | `7.84x` | **PASS** (`<= 9.0x` preferred) |
| Neg Controls (`quad` / `alloc`) | — | `46.11x` / `25.60x` | **REJECT** (`> 10.5x` hard cap) |

## Reproducing

```bash
make test
make bench
make neg
make chart
make clean
```
