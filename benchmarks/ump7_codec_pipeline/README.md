# `ump7_codec_pipeline`

**UMP-7 (§6.0) — Multi-Stage Codec Pipeline Fusion (`0 B` Elided Intermediate Heap) vs. Idiomatic C11 `-O3`.**

Combines two modular multi-stage codec pipelines written as separate stage functions with zero manual fusion:
1. **`fused_packet_pipeline(n)` (`bench_zero_ump7_codec_fused`, `ExpectZero`):** 4-stage packet codec (`gen_packets -> keep_target_packets -> scale_payloads -> sum_packets`) deforested by `cross_fn_fuse` to **`0 B` intermediate heap**.
2. **`wire_hex_tlv_pipeline(n)` (`bench_ump7_codec_wire`):** 3-stage binary wire decoder (`Bytes -> Bytes -> [Frame] -> int`) exercising ASCII hex decoding, TLV framing, and `.where` + `.fold`.

## Build & Run

```bash
# C11 baseline
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -Wall -Wextra -Werror c/main.c -lm -o ump7_codec_pipeline_c
./ump7_codec_pipeline_c 8192

# Pure Zed (AOT ELF)
zedc fmt --check zed/main.zed
zedc check --deny-warnings --dot-assign zed/main.zed
zedc doc --strict-links zed/main.zed
ZED_RT_ASSERT_UNIQUE=1 zedc test --dot-assign zed/main.zed
zedc build --dot-assign --strip --no-dwarf --opt release -o ump7_codec_pipeline_zed zed/main.zed
zedc check-exe --dot-assign ump7_codec_pipeline_zed zed/main.zed
./ump7_codec_pipeline_zed 8192

# Core-0 Hardware-PMU 1x -> 8x scaling (enforces ExpectZero on bench_zero_ump7_codec_fused)
taskset -c 0 env ZED_RT_ASSERT_UNIQUE=1 ZED_BENCH_REQUIRE_PMU=1 zedc bench --require-pmu --dot-assign --size 512 --runs 5 zed/main.zed
```

## Reference Outputs (Bit-Identical Across C11 & Zed)

- `N = 64`: `n=64 fused_sum=195760 matched=16 wire_sum=65248`
- `N = 8192`: `n=8192 fused_sum=198268928 matched=2048 wire_sum=66088960`

## Core-0 Measurements (`N = 8,192`, Pinned Core 0)

| Metric | Value |
| --- | ---: |
| C11 `-O3 -march=native -flto` | 4.798 ms (643,603 insns) |
| Zed `--opt off` AOT | 67.355 ms (202,827,000 insns) |
| Zed `--opt release` AOT | 61.412 ms (181,177,372 insns) |
| Zed `--opt release` / C11 `-O3` | 12.80x wall (281.50x insns — wire `Bytes` hotspot) |
| PMU `bench_zero_ump7_codec_fused` (`512 -> 4096`) | **PASS `ExpectZero`**: 7.72x insns (`83,250 -> 642,354`), **`0 -> 0 B` heap** |
| PMU `bench_ump7_codec_wire` (`512 -> 4096`) | 8.14x insns, 8.04x heap (`471,672 -> 3,791,144 B`) |
| Stripped AOT ELF Size | 350,496 B (342 KiB) (`< 1 MB`, 0 debug/RPATH/compiler syms) |
