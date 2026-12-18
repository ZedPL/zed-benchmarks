# `ump7_sm_product`

**UMP-7 (§6.0) — State-Machine Product Fusion (Law M4) vs. Idiomatic C11 `-O3`.**

Compares modular Law M4 producer->consumer RLE decoding + early-exit 3-token sync marker scanning (`decode_rle_stream -> scan_marker_fsm`) against a zero-heap lockstep product FSM (`fused_fsm_stream`, `bench_zero_ump7_sm_fused` with `ExpectZero`) and idiomatic C11 `-O3`.

## Build & Run

```bash
# C11 baseline
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -Wall -Wextra -Werror c/main.c -lm -o ump7_sm_product_c
./ump7_sm_product_c 16384

# Pure Zed (AOT ELF)
zedc fmt --check zed/main.zed
zedc check --deny-warnings --dot-assign zed/main.zed
zedc doc --strict-links zed/main.zed
ZED_RT_ASSERT_UNIQUE=1 zedc test --dot-assign zed/main.zed
zedc build --dot-assign --strip --no-dwarf --opt release -o ump7_sm_product_zed zed/main.zed
zedc check-exe --dot-assign ump7_sm_product_zed zed/main.zed
./ump7_sm_product_zed 16384

# Core-0 Hardware-PMU 1x -> 8x scaling (enforces ExpectZero on bench_zero_ump7_sm_fused)
taskset -c 0 env ZED_RT_ASSERT_UNIQUE=1 ZED_BENCH_REQUIRE_PMU=1 zedc bench --require-pmu --dot-assign --size 2048 --runs 5 zed/main.zed
```

## Reference Outputs (Bit-Identical Across C11 & Zed)

- `N = 64`: `n=64 pos=77 sum=1743 fpos=77 fsum=1743`
- `N = 16384`: `n=16384 pos=19661 sum=393380 fpos=19661 fsum=393380`

## Core-0 Measurements (`N = 16,384`, Pinned Core 0)

| Metric | Value |
| --- | ---: |
| C11 `-O3 -march=native -flto` | 2.745 ms (1,372,974 insns) |
| Zed `--opt off` AOT | 15.845 ms (48,563,642 insns) |
| Zed `--opt release` AOT | 7.884 ms (12,397,132 insns) |
| Zed `--opt release` / C11 `-O3` | 2.87x wall (9.03x insns) |
| PMU `bench_zero_ump7_sm_fused` (`2048 -> 16384`) | **PASS `ExpectZero`**: 7.96x insns (`658,628 -> 5,243,494`), **`0 -> 0 B` heap** |
| PMU `bench_ump7_sm_m4` (`2048 -> 16384`) | 7.81x insns (`1,855,604 -> 14,498,092`), 7.96x heap (`65,896 -> 524,720 B`) |
| Stripped AOT ELF Size | 268,576 B (262 KiB) (`< 1 MB`, 0 debug/RPATH/compiler syms) |
