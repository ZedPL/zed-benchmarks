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
