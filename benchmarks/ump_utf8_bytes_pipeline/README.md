# `ump_utf8_bytes_pipeline`

**Unified Memory Plan — `Bytes`/ASCII Pipeline Deforestation & FNV-1a Checksum.**

Generates `n` deterministic printable ASCII bytes, trims a slice window, filters out delimiters and whitespace via `.where`, uppercases ASCII lowercase bytes, and computes a 32-bit FNV-1a checksum (`kept`, `chk`), paired with a modular multi-pass C11 `malloc`/`free` buffer baseline.

## Build & Run
```bash
# C11 baseline
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -Wall -Wextra -Werror c/main.c -lm -o ump_utf8_bytes_pipeline_c
./ump_utf8_bytes_pipeline_c 16384

# Pure Zed (AOT ELF)
zedc fmt --check zed/main.zed
zedc check --deny-warnings --dot-assign zed/main.zed
zedc build --dot-assign --strip --no-dwarf --opt release -o ump_utf8_bytes_pipeline_zed zed/main.zed
zedc check-exe --dot-assign ump_utf8_bytes_pipeline_zed zed/main.zed
./ump_utf8_bytes_pipeline_zed 16384

# Core-0 Hardware-PMU 1x -> 8x scaling
taskset -c 0 env ZED_BENCH_REQUIRE_PMU=1 zedc bench --require-pmu --dot-assign --size 2048 --runs 5 zed/main.zed
```

## Reference Outputs (Bit-Identical Across C & Zed)
- `N = 2048` (`smoke_n`): `n=2048 kept=1415 chk=c9051e55`
- `N = 16384` (`bench_n`): `n=16384 kept=11318 chk=6de15b16`

## Latest Core-0 Measurements (`zedc` `824efb6b9`, Pinned Core 0)

| Metric | Value |
| --- | ---: |
| C11 `-O3 -march=native -flto` (`N = 16,384`) | 1.214 ms |
| Zed `--opt off` AOT (`N = 16,384`) | 7.672 ms |
| Zed `--opt release` AOT (`N = 16,384`) | 6.782 ms |
| Rel / Off Ratio | 0.884x |
| Zed `--opt release` / C11 `-O3` | 5.59x |
| Core-0 PMU Retired Instructions (`2,048 -> 16,384`) | `5,296,849 -> 44,233,525` (8.35x) |
| Core-0 PMU Heap Bytes (`2,048 -> 16,384`) | `279,400 -> 2,210,528 B` (7.91x) |
| Stripped AOT ELF Size | 297,248 B (290 KiB) (`< 1 MB`, 0 debug/RPATH/compiler syms) |
