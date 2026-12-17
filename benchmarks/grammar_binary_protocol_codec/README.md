# `grammar_binary_protocol_codec` — Fixed-Width 14-Byte `struct ... grammar` Telemetry Codec

Apples-to-apples §9.5 benchmark exercising `#64`'s register-packed `<= 14 B` `SmallBytes` `struct ... grammar` serialization and parsing (`TelemetryHeader.serializeBytes` / `TelemetryHeader.parseBytes`) in a zero-heap-growth roundtrip encode/decode/validate/checksum loop over `N` deterministic telemetry frames against an idiomatic naive C11 (`gcc -O3 -march=native`) implementation.

![grammar_binary_protocol_codec Core-0 PMU Results](grammar_binary_protocol_codec.svg)

## Headline Core-0 Hardware PMU Results (`ZED_BENCH_REQUIRE_PMU=1`, `N = 65,536`)

| Metric | C11 (`-O3 -march=native`) | Zed AOT (`zedc --opt release --strip`) | Ratio / Status |
| :--- | ---: | ---: | :--- |
| Output Checksum (`N=65,536`) | `747,687,975` | `747,687,975` | **Bit-for-bit 1:1** |
| Truncated `#syntaxError` Check | `1` (rejected) | `1` (rejected) | **PASS** |
| Core-0 Instructions | `2,459,720` | `327,336,338` | `133.08x` |
| Core-0 Cycles | `1,342,892` | `83,461,628` | `62.15x` (`3.92` IPC) |
| Peak RSS (`8K -> 64K`) | `0 KB` | `184 KB -> 176 KB` | **Flat `O(1)` (`0 B` heap growth)** |
| Stripped ELF Size | `14.2 KB` (`14,496 B`) | `279.2 KB` (`285,936 B`) | **PASS** (`< 1 MB`, `0` debug/RPATH) |
| Zed `1x -> 8x` Scaling (`8K -> 64K`) | — | `7.96x` | **PASS** (`<= 9.0x` preferred) |
| Neg Controls (`quad` / `alloc`) | — | `46.10x` / `24.28x` | **REJECT** (`> 10.5x` hard cap) |
| 4-Way Parity (`--diff-interp`) | — | `diff-interp OK` | **PASS** (`ZED_RT_ASSERT_UNIQUE=1`) |

## Reproducing

```bash
make test
make bench
make neg
make chart
make clean
```
