# Streaming Multi-Stage Codec Pipeline (`LZ4` + `Varint/Protobuf` UMP Deforestation) Shootout

Multi-stage **decode -> filter -> aggregate** streaming benchmark comparing idiomatic pure Zed (staged intermediate `[ProtoRecord]` arrays vs. UMP-deforested single-pass fused streaming) against idiomatic C11 `-O3 -march=native` (naive intermediate-buffer C vs. hand-fused C).

## Pipeline Workload

1. **Framed LZ4 Block Decompression** (`"LZ41"` magic + 4-byte LE raw length + LZ4 token/literal/match stream).
2. **Protobuf / LEB128 Varint Record Decoding** (wire tags `0x08` `id`, `0x10` `metric`, `0x18` `flags`).
3. **Predicate Filtering**: `(flags & 3) == 1 && metric >= 128`.
4. **Statistical Aggregation**: `count`, `sum`, `min`, `max`, folded into deterministic 64-bit checksum `count * 1000003 + sum + min_v * 31 + max_v * 17`.

## Measured Results (Core-0 Hardware PMU, `n = 32 -> 256`)

| Implementation | Checksum (`n=256`) | PMU Insns (`n=32`) | PMU Insns (`n=256`) | `1x->8x` Ratio | Heap (`n=256`) |
|---|---:|---:|---:|---:|---:|
| Zed Staged (`[ProtoRecord]` buffers) | `96139306` | `602,163` | `4,306,725` | `7.152x` (`O(n)`) | `130,824 B` |
| **Zed UMP Fused** (zero `Record[]`) | `96139306` | `185,218` | `852,358` | `4.602x` (`O(n)`) | `99,136 B` (`-24.2%`) |
| C11 `-O3 -march=native` Naive | `96139306` | `3,507` | `23,769` | `6.778x` (`O(n)`) | `14,294 B` |
| C11 `-O3 -march=native` Hand-Fused | `96139306` | `2,810` | `20,318` | `7.231x` (`O(n)`) | `2,006 B` (`7.13x` less) |

- **4-Way Parity**: Zed Cranelift JIT (`96139306`) == Zed stripped AOT ELF (`305,600 B < 1 MB`, `int:96139306`) == C11 Naive (`96139306`) == C11 Hand-Fused (`96139306`).
- **Zed UMP Deforestation Delta**: `5.05x` fewer retired hardware instructions and `-24.2%` less heap allocation vs. staged intermediate-array Zed.
- **Fail-Closed Negative Controls** (`zed/neg_controls.zed`): `bench_neg_quadratic` fails closed (`59.64x > 10.5x`), `bench_zero_neg_unexpected_alloc` fails closed (`576 -> 4232 B` under `ExpectZero`), and corrupt LZ4 header/offset frames reject cleanly.

![LZ4 + Varint/Protobuf UMP Deforestation Shootout](lz4_zstd_codec_shootout.svg)
