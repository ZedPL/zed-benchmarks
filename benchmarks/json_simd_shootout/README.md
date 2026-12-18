# SWAR/SIMD JSON Structural-Index Parser & Validator Shootout (`json_simd_shootout`)

Apples-to-apples Core-0 Hardware-PMU shootout comparing a pure-Zed staged SWAR JSON structural-index
parser, RFC 8259 validator, and fused field-sum query (`zed/swar_stage1.zed` + `zed/json_simd.zed`)
against an idiomatic C11 `-O3 -march=native` 64-bit SWAR baseline (`c/json_simd.c`).

![JSON SWAR/SIMD Shootout Chart](./json_simd_shootout.svg)

## Architecture

- **Stage 1 (SWAR Structural-Index Scanner)**: Scans `Bytes` with word-parallel SWAR fast-skip inside
  strings (detecting `"`, `\`, and control chars `< 0x20` while strictly validating `\uXXXX` and
  single-char escapes) and writes packed `(pos << 8) | kind` entries into a preallocated `[int]` tape
  reused in-place (`RC == 1`, zero per-pass heap allocations).
- **Stage 2 (Fail-Closed RFC 8259 Validator + Fused Field-Sum Query)**: Walks the structural tape in
  one linear pass with a reused `RC == 1` nesting stack (`MAX_DEPTH = 64`), strictly validating
  brackets, object keys, colons, commas, literals, numbers, and trailing bytes while fusing `"amount"`
  and `"qty"` accumulation via zero-copy `Bytes.slice` (zero AST allocation).
- **Fail-Closed Negative Controls (10/10)**: Both Zed and C11 reject all 10 malformed JSON classes
  with identical non-zero error codes (unclosed string, invalid escape, unescaped control char,
  trailing comma, mismatched bracket, unquoted key, missing colon, bad literal, leading-zero number,
  trailing garbage).

## Core-0 Hardware-PMU Results (Median of 5 Runs, `ZED_BENCH_REQUIRE_PMU=1`)

| Scale | Impl | Wall (ms) | Insns | Cycles | IPC | RSS | Checksum |
| :--- | :--- | ---: | ---: | ---: | ---: | ---: | :--- |
| `1x` (1024x25) | C11 `-O3` | 41.31 | 193,760,086 | 37,485,997 | 5.17 | 384 KB | `05afe972` |
| `1x` (1024x25) | ZedPL AOT | 369.69 | 1,554,769,006 | 311,847,198 | 4.99 | 1,724 KB | `05afe972` |
| `8x` (8192x25) | C11 `-O3` | 344.13 | 1,549,725,747 | 296,655,701 | 5.22 | 3,200 KB | `2f9620f0` |
| `8x` (8192x25) | ZedPL AOT | 3,522.87 | 12,436,745,639 | 2,539,737,885 | 4.90 | 7,804 KB | `2f9620f0` |

- **`1x -> 8x` PMU Scaling**: ZedPL **7.999x** instructions / **8.144x** cycles (`<= 9.0x` PASS); C11
  **7.998x** instructions / **7.914x** cycles.
- **ZedPL vs C11 Gap**: **8.02x** instructions, **8.32x** cycles (`1x`), **8.95x** wall (`1x`), with
  matching IPC (**4.99** vs **5.17**).
- **Stripped AOT ELF**: **456,992 bytes (446 KB)** `< 1 MB`, `0` DWARF lines, `0` compiler symbols,
  `0` RPATHs, `ZED_RT_ASSERT_UNIQUE=1` clean, `diff-interp` 4-way parity verified.

## Reproduce

```bash
zedc check --deny-warnings --dot-assign benchmarks/json_simd_shootout/zed/json_simd.zed
zedc fmt --check benchmarks/json_simd_shootout/zed
zedc run --diff-interp benchmarks/json_simd_shootout/zed/json_simd.zed -- 16 2
zedc build --opt release --strip --no-dwarf -o /tmp/json_simd_zed \
  benchmarks/json_simd_shootout/zed/json_simd.zed
gcc -O3 -march=native -std=c11 -Wall -Wextra -Werror -o /tmp/json_simd_c \
  benchmarks/json_simd_shootout/c/json_simd.c
gcc -O2 -Wall -Wextra -Werror -o /tmp/pmu_run benchmarks/json_simd_shootout/pmu_run.c
ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1 /tmp/pmu_run -- /tmp/json_simd_zed 1024 25
ZED_BENCH_REQUIRE_PMU=1 /tmp/pmu_run -- /tmp/json_simd_c 1024 25
zedc run benchmarks/json_simd_shootout/zed/plot_svg.zed \
  > benchmarks/json_simd_shootout/json_simd_shootout.svg
```
