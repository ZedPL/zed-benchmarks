# `ump_record_sroa_pipeline`

**Unified Memory Plan — UMP-3A + UMP-1B Multi-Stage `RecordMake` / `RecordWith` SROA Pipeline.**

Runs a hot `n`-step pipeline constructing a multi-field structural record (`RecordMake`), passing it through private update stages (`RecordWith` functional field updates), and projecting a scalar digest, paired with a naive C11 heap-allocated struct update baseline.

## Build & Run
```bash
# C11 baseline
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -Wall -Wextra -Werror c/main.c -lm -o ump_record_sroa_pipeline_c
./ump_record_sroa_pipeline_c 100000

# Pure Zed (AOT ELF)
zedc fmt --check zed/main.zed
zedc check --deny-warnings --dot-assign zed/main.zed
zedc build --dot-assign --strip --no-dwarf --opt release -o ump_record_sroa_pipeline_zed zed/main.zed
zedc check-exe --dot-assign ump_record_sroa_pipeline_zed zed/main.zed
./ump_record_sroa_pipeline_zed 100000

# Core-0 Hardware-PMU 1x -> 8x scaling
taskset -c 0 env ZED_BENCH_REQUIRE_PMU=1 zedc bench --require-pmu --dot-assign --size 12500 --runs 5 zed/main.zed
```

## Reference Outputs (Bit-Identical Across C & Zed)
- `N = 12500` (`smoke_n`): `n=12500 digest=11381972`
- `N = 100000` (`bench_n`): `n=100000 digest=91102334`

## Latest Core-0 Measurements (`zedc` `824efb6b9`, Pinned Core 0)

| Metric | Value |
| --- | ---: |
| C11 `-O3 -march=native -flto` (`N = 100,000`) | 4.188 ms |
| Zed `--opt off` AOT (`N = 100,000`) | 19.043 ms |
| Zed `--opt release` AOT (`N = 100,000`) | 14.742 ms |
| Rel / Off Ratio | 0.774x |
| Zed `--opt release` / C11 `-O3` | 3.52x |
| Core-0 PMU Retired Instructions (`12,500 -> 100,000`) | `27,581,421 -> 220,645,548` (8.00x) |
| Core-0 PMU Heap Bytes (`12,500 -> 100,000`) | `1,800,000 -> 14,400,000 B` (8.00x) |
| Stripped AOT ELF Size | 239,904 B (234 KiB) (`< 1 MB`, 0 debug/RPATH/compiler syms) |
