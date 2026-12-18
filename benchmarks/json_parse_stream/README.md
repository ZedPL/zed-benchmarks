# `json_parse_stream` — Fused Zero-Alloc Streaming JSON Structural Parser & Validator

Pure-Zed vs. C11 (`gcc -O3 -march=native -flto -ffp-contract=off -std=c11`) streaming RFC-8259
JSON structural parser, validator, and numeric/string field aggregator.

## Workload & Architecture

Both `zed/main.zed` and `c/main.c` synthesize `N` deterministic JSON records (default `N = 65536`,
`5,255,752` ASCII bytes) from the same 31-bit LCG (`seed = 1337`):

- **7/8 valid records** (`57,344` at `N = 65536`): nested objects, arrays, escaped strings,
  positive and negative integers, booleans (`true`/`false`), and `null`.
- **1/8 malformed records** (`8,192` at `N = 65536`): four distinct RFC-8259 structural/lexical
  error classes (trailing comma, mismatched bracket, invalid escape `\q`, truncated literal `tru`).

Neither implementation allocates an intermediate AST, DOM, token array, or per-record string.
Every ASCII byte streams directly through a register-resident state machine (`MODE_WS`, `MODE_STR`,
`MODE_ESC`, `MODE_NUM`, `MODE_LIT`, `MODE_ERR`) tracking container nesting (`depth` + 16-bit
object/array bitmask), string hashes (`h = (h * 31 + b) & 0xFFFFFF`), signed numeric sums, and a
56-bit rolling checksum.

### Canonical Bit-Exact Outputs

Identical across `--interp`, `--opt off`, `--opt release`, stripped AOT ELF, and C11 `-O3`:

| `N` | Bytes | Valid | Invalid | Nums | Strs | Sum | Checksum (`chk`) |
|---:|---:|---:|---:|---:|---:|---:|---|
| 16 | 1,285 | 14 | 2 | 70 | 118 | 6,691,583 | `46d26ad0feb551` |
| 64 | 5,130 | 56 | 8 | 280 | 472 | 29,699,407 | `f8fa4cbcd7646f` |
| 8192 | 657,012 | 7,168 | 1,024 | 35,840 | 60,416 | 3,716,711,626 | `e2cf582584d5a2` |
| 65536 | 5,255,752 | 57,344 | 8,192 | 286,720 | 483,328 | 30,187,760,698 | `97042474a686ea` |

## Optimization Progression & Core-0 Hardware-PMU Results

Measured pinned to Core 0 (`taskset -c 0 ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1`, 5-run
medians at `N = 65536`, `5,255,752` bytes; wall time reflects VM CPU quota throttling, so hardware
PMU `insns` and `cycles` are the primary deterministic metrics):

| Implementation | Insns | Cycles | Insns/B | Cyc/B | IPC | Wall ms (med/best) | ELF B |
|---|---:|---:|---:|---:|---:|---:|---:|
| **C11 `-O3 -march=native`** | 181,845,076 | 57,623,885 | 34.60 | 10.96 | 3.16 | 54.97 / 38.56 | 20,080 |
| Zed V1 (boxed `ParserSt`) | 3,427,480,463 | 776,438,527 | 652.14 | 147.73 | 4.41 | — | 551,200 |
| Zed V2 (fused `Chunk59`) | 567,422,670 | 112,217,944 | 107.96 | 21.35 | 5.06 | — | 215,328 |
| Zed V4 (leaf `step_ws`) | 463,684,699 | 111,566,380 | 88.22 | 21.23 | 4.16 | — | 219,424 |
| Zed V6 (inline 167-LOC) | 411,396,338 | 88,087,912 | 78.28 | 16.76 | 4.67 | — | 227,616 |
| **Zed Final (zero-BigInt)** | 404,448,621 | 87,369,186 | 76.95 | 16.62 | 4.63 | 137.77 / 129.01 | 215,328 |

### Throughput, Scaling & Memory Summary (`N = 8192 -> 65536`)

- **Speedup vs. Zed V1**: **8.47x** fewer retired instructions and **8.89x** fewer hardware cycles.
- **Zed Final vs. C11 `-O3`**: **1.52x** hardware cycles (`87.37M` vs. `57.62M`), **2.22x** retired
  instructions (`404.45M` vs. `181.85M`), higher IPC (`4.63` vs. `3.16`). At `N = 65536` (`5.26 MB`),
  best observed wall throughput is `40.7 MB/s` (`1,968.5 ns/record`) vs. C11 `136.3 MB/s`
  (`588.4 ns/record`) under container CPU throttling.
- **`1x -> 8x` Linear Scaling (`8192 -> 65536`)**:
  - C11: `7.963x` insns (`22.84M -> 181.85M`), `7.553x` cycles (`7.63M -> 57.62M`).
  - Zed Final: `7.959x` insns (`50.81M -> 404.45M`), `7.563x` cycles (`11.55M -> 87.37M`).
- **Heap & Zero-Leak Verification**: `heap_1x_delta = 192 B`, `heap_8x_delta = 192 B` (constant
  `O(1)` single final `BenchTotals` record, `0.000 B/record`), `heap_live_objects` delta `= 0`, and
  `zedc mem` reports `rc=0, mix=0, dup=0, drop=0` across `pack_u32`, `next_chunk`, `step_lit`,
  `finish_num`, `step_ws`, `pack_rec`, and `parse_record` (`run_parser`: `mix=0, drop=0`).

## Compiler & Runtime Gaps Discovered

1. **Silent `BigInt` promotion on near-64-bit multiplies (`chk * 131`)**: Because `U56` (`2^56 - 1`)
   multiplied by `131` exceeds `i64::MAX` (`9.44e18 > 9.22e18`), `zedc` silently promoted the
   expression in `run_parser` to a heap-allocated `BigInt` (`mix=12, drop=12`, `447,936 B` heap at
   `N = 65536`). Rewriting as `shl(bitAnd(chk, 562949953421311), 7) + chk * 3` kept all
   intermediates within 58 bits, eliminating `447.7 KB` of heap allocations, `44.8M` instructions,
   and `13.5M` cycles. Adding a modular `bitAnd(a * b, MASK)` lowering in `zedc` would avoid this
   footgun automatically.
2. **No cross-function inlining for multi-branch leaf helpers**: `zedc` leaves `next_chunk`,
   `pack_u32`, `step_ws`, `finish_num`, and `step_lit` as out-of-line `call` instructions (~2.4M
   calls at `N = 65536`), whereas `gcc -O3 -flto` inlines all helpers and collapses `switch (mode)`
   into a single register-allocated loop.
3. **Heap-boxing of multi-field record returns & lack of stack byte buffers**: Returning a 3-field
   record (`ParserSt` in V1) across hot calls boxed on the heap (`rc=49, drop=32`). Manual
   bit-packing into `U56`/`Chunk59`/`RecPack` removes all heap traffic but incurs extra 64-bit
   mask/shift instructions (`movabs`) relative to C11's unpacked `uint8_t` fields and `uint8_t[128]`
   stack buffer.

## Building & Running

```sh
make parity          # Builds C11 + stripped Zed AOT, checks fmt/lint, verifies bit-exact parity
make bench N=65536   # Runs Core-0 pinned C11 and Zed AOT binaries at N=65536
make clean           # Removes build artifacts
```
