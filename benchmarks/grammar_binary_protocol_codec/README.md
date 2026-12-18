# `grammar_binary_protocol_codec` — Fixed-Width 14-Byte `struct ... grammar` Telemetry Codec

Apples-to-apples benchmark exercising register-packed `<= 14 B` `SmallBytes` `struct ... grammar`
serialization and parsing (`TelemetryHeader.serializeBytes` / `TelemetryHeader.parseBytes`) in a
flat-RSS roundtrip encode/decode/validate/checksum loop over `N` deterministic telemetry frames against
an idiomatic C11 (`gcc -O3 -march=native -flto -ffp-contract=off -std=c11`) baseline.

![grammar_binary_protocol_codec Core-0 PMU Results](grammar_binary_protocol_codec.svg)

## Headline Core-0 Hardware PMU Results (`taskset -c 0 ZED_BENCH_REQUIRE_PMU=1`, `N = 65,536`)

| Metric | C11 (`-O3 -flto -std=c11`) | Zed AOT (`--opt release --strip`) | Ratio / Status |
| :--- | ---: | ---: | :--- |
| Output Checksum (`N=65,536`) | `747,687,975` | `747,687,975` | **Bit-for-bit 1:1** |
| Truncated `#syntaxError` Check | `1` (rejected) | `1` (rejected) | **PASS** |
| Core-0 Instructions | `2,482,248` | `338,124,711` | `136.22x` |
| Core-0 Cycles | `1,207,706` | `79,326,587` | `65.68x` (`4.26` IPC) |
| Peak RSS (`8K -> 64K`) | `0 KB -> 0 KB` | `456 KB -> 456 KB` | **Flat `O(1)` (`0 KB` delta)** |
| Stripped ELF Size | `14,496 B` | `343,088 B` (`335 KB`) | **PASS** (`< 1 MB`, `0` debug/RPATH) |
| Zed `1x -> 8x` Scaling (`8K -> 64K`) | `5.69x` | `7.96x` | **PASS** (`<= 9.0x` preferred) |
| Neg Controls (`quad` / `alloc`) | — | `44.21x` / `22.69x` | **REJECT** (`> 10.5x` hard cap) |
| 4-Way Parity (`--diff-interp`) | — | `diff-interp OK` | **PASS** (`ZED_RT_ASSERT_UNIQUE=1`) |

## Compiler/Runtime Bottleneck Note

Pure-Zed strength reductions (`fault_ctr`, `bitAnd(next_state, 63)`, `seq_acc`, `ts_base`, removing
redundant `bad'` and inner `mod HASH_MOD`) eliminated all `dup` ops (`6 -> 0`) and trimmed `4.24M`
instructions (`342.36M -> 338.12M`) and `9.5 KB` of ELF size (`352,576 B -> 343,088 B`). The remaining
gap vs. C11 `-O3` is an irreducible `zedc` codegen/runtime bottleneck inside `run_roundtrip`: although
`bin_ser.rs` and `bin_parse.rs` hit the inline `SmallBytes` fast path, each iteration still executes
four heap alloc+free pairs (`zed_rt_record_make` for the bypassed input `TelemetryHeader`, two 186-byte
`ZUG1` grammar-program `ConstVal::Str` materializations not hoisted by LICM, and `zed_rt_record_make` in
`bin_parse.rs::emit_sorted_record`) plus three boxed `zed_rt_record_get` lookups.

## Reproducing

```bash
make test
make bench
make neg
make chart
make clean
```
