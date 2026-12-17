# 4-Way Protobuf Serialization & Deserialization Benchmark Suite

Rigorous, reproducible 4-way Protobuf benchmark suite comparing:

1. **Google C/C++ Protobuf (`protoc 3.21.12` / `libprotobuf`, `g++ -O3 -march=native`)** —
   both `StockHeap` (`ParseFromArray` / `SerializeToArray`) and `StockArena`
   (`google::protobuf::Arena`).
2. **Wolaz Protobuf (`v1.0.2`, `a025df3`, `g++ -O3 -march=native`)** — built from
   upstream `https://github.com/woven-by-toyota/wolaz-protobuf` (`protoc-gen-wolaz` +
   `runtime/src/wolaz.cpp`), measuring both `cold` (fresh `encoder_context`) and `warm`
   (reused `encoder_context`) serialize paths, plus lazy decode (`0.00 B/op` heap).
3. **Rust `buffa` (`v0.9.2`, `54a5a07`, `RUSTFLAGS="-C target-cpu=native"`, `features = ["std", "fast-utf8"]`)** —
   built from upstream `https://github.com/anthropics/buffa` (`opt-level = 3`,
   `lto = "fat"`, `codegen-units = 1`, `panic = "abort"`, `strip = "symbols"`,
   `json`/`text`/`reflect` disabled), measuring `buffa_owned` (`Message::encode` /
   `decode_from_slice`), `buffa_view` (`ViewEncode::encode_with_cache` / `decode_view`),
   and `buffa_lazy` (`LazyMessageView::decode_lazy`).
4. **Zed (`zedc 90b7d4a71`, `zedc build --opt release --strip`)** — pure-Zed single-pass
   scalar-cursor reverse-buffer encoder (`wire_enc.zed`, `tree_enc.zed`) and zero-alloc
   decoder (`wire.zed`, `workloads.zed`, `workloads_wide.zed`, `workloads_map.zed`,
   `tree_workload.zed`) using pure-leaf bounded `i64`-unboxed domain types (`Byte`,
   `Pos`, `M31`, `U32`, `U62`, `I60`, `I62`, `ByteBuf`), Perceus `RC=1` in-place
   mutation (`0.00 B/op` heap across all 10/10 operations), hotness leaf inlining, and
   symbolic loop bounds-check elimination.

## Shared Proto3 Workloads (`schema/bench.proto`)

| # | Workload | Wire Bytes | Shared Checksum | Characteristics |
|---|----------|-----------:|----------------:|-----------------|
| 1 | `telemetry_flat` | 129 | `1858438902` | Flat sensor frame: varint, `sint64`, `fixed32`, `fixed64`, `double`, `bool`, UTF-8 |
| 2 | `packed_varints` | 2509 | `2029532451` | 512 packed `int64` + 512 packed `uint32` varints (exposes Wolaz 2-pass `count_packed`) |
| 3 | `deep_nested_tree` | 394 | `2118477131` | 5-level binary tree (31 nested submessages + `oneof`s; stresses `LEN` framing) |
| 4 | `wide_selective_route` | 420 | `1724868095` | 26 fields; consumer reads only `route_id`, `priority`, and `metrics` sum |
| 5 | `map_and_strings` | 404 | `553560104` | 12 `map<string, int64>` entries + UTF-8 strings + repeated tags + `bytes` |

## Cross-Implementation Wire Interop & 4-Way Parity

- **60/60 Cross-Implementation Wire Interop PASS**: Every encoder (`google`, `wolaz`,
  `buffa`, `zed`) verified by all 3 other decoders across all 5 workloads (`12`
  directions × `5` workloads = `60/60` PASS; `bench_buffa --verify-wire` asserts
  `owned`, `view`, and `lazy` decoders all match the expected checksum).
- **4-Way Zed Parity PASS (`ZED_RT_ASSERT_UNIQUE=1`)**: `zed/kernel_parity.zed`
  produces identical combined checksum `1462395538` across `--interp`, `--opt off`,
  `--opt release`, and stripped AOT ELF (`366,824` bytes `< 1 MB`).
- **Core-0 PMU `1x -> 8x` Scaling PASS**:
  - Zed: `packed_encode_linear` (`4.60x`), `packed_decode_linear` (`7.81x`),
    `selective_skip_const` (`1.00x`), with both fail-closed negative controls
    (`neg_quadratic_pmu`, `neg_alloc_pmu`) rejecting as expected (`REJECTED_FAIL_CLOSED`).
  - Rust `buffa`: `PackedVarintsView::decode_view` `N = 128 -> 1024` verified linear in
    `[4.0x, 12.0x]` under Core-0 PMU, plus quadratic blowup negative control (`> 20x`).
- **Stripped ELF Sizes (all `< 1 MB`, `0` debug/symtab/RPATH/compiler symbols)**:
  - `bench_wolaz`: `105,120` bytes (statically linked to `wolaz.o`)
  - `bench_google`: `193,000` bytes (dynamically linked to `libprotobuf.so`)
  - `plot_protobuf_3way`: `296,776` bytes (pure-Zed SVG chart generator)
  - `pmu_scaling`: `301,248` bytes
  - `zed_kernel_parity`: `366,824` bytes
  - `bench_zed`: `478,696` bytes
  - `bench_buffa`: `608,992` bytes (static Rust LTO+strip, `json`/`text`/`reflect` off)
  - `interop_zed`: `985,904` bytes

## Pinned Core-0 Hardware-PMU Results (`ZED_BENCH_REQUIRE_PMU=1 taskset -c 0`, 20k Base Iters)

### Serialize (`RetiredInstructions/op`, `ns/op`, Heap `B/op`)

| Workload | Google Heap | Google Arena | Wolaz Warm | Buffa Owned | Buffa View | Zed (`90b7d4a71`) |
|----------|-------------|--------------|------------|-------------|------------|-------------------|
| `telemetry_flat` | `1,959` / `387 ns` / `108 B` | `2,181` / `550 ns` / `44 B` | `619` / `287 ns` / `0 B` | `1,216` / `376 ns` / `32 B` | `879` / `239 ns` / `0 B` | `7,860` / `2,162 ns` / `0 B` |
| `packed_varints` | `82,088` / `13,042 ns` / `24,544 B` | `80,903` / `13,099 ns` / `0 B` | `25,900` / `3,573 ns` / `0 B` | `50,394` / `9,358 ns` / `6,144 B` | `33,577` / `6,028 ns` / `0 B` | `152,250` / `21,914 ns` / `0 B` |
| `deep_nested_tree` | `28,185` / `7,415 ns` / `2,704 B` | `19,150` / `4,668 ns` / `0 B` | `3,785` / `1,065 ns` / `0 B` | `12,298` / `3,118 ns` / `2,258 B` | `5,638` / `896 ns` / `0 B` | `35,761` / `6,166 ns` / `0 B` |
| `wide_selective_route` | `11,091` / `2,478 ns` / `1,820 B` | `10,044` / `2,133 ns` / `556 B` | `2,043` / `564 ns` / `0 B` | `4,149` / `920 ns` / `493 B` | `2,464` / `318 ns` / `0 B` | `31,129` / `6,351 ns` / `0 B` |
| `map_and_strings` | `29,235` / `8,957 ns` / `1,946 B` | `26,967` / `7,945 ns` / `522 B` | `1,997` / `524 ns` / `0 B` | `15,676` / `4,104 ns` / `1,071 B` | `1,974` / `314 ns` / `0 B` | `43,762` / `8,836 ns` / `0 B` |

### Deserialize (`RetiredInstructions/op`, `ns/op`, Heap `B/op`)

| Workload | Google Heap | Google Arena | Wolaz (Lazy) | Buffa Owned | Buffa View | Buffa Lazy | Zed (`90b7d4a71`) |
|----------|-------------|--------------|--------------|-------------|------------|------------|-------------------|
| `telemetry_flat` | `3,229` / `909 ns` / `95 B` | `3,454` / `924 ns` / `31 B` | `3,126` / `879 ns` / `0 B` | `2,626` / `648 ns` / `32 B` | `2,134` / `532 ns` / `0 B` | `2,101` / `870 ns` / `0 B` | `32,738` / `8,533 ns` / `0 B` |
| `packed_varints` | `43,699` / `8,047 ns` / `24,544 B` | `42,515` / `9,473 ns` / `0 B` | `98,265` / `20,277 ns` / `0 B` | `32,448` / `6,435 ns` / `14,396 B` | `35,403` / `6,296 ns` / `6,144 B` | `35,415` / `6,359 ns` / `6,144 B` | `83,061` / `11,124 ns` / `0 B` |
| `deep_nested_tree` | `32,387` / `8,299 ns` / `2,704 B` | `23,360` / `5,878 ns` / `0 B` | `16,196` / `3,382 ns` / `0 B` | `18,771` / `4,886 ns` / `4,194 B` | `17,500` / `4,789 ns` / `3,136 B` | `16,112` / `3,490 ns` / `960 B` | `37,752` / `5,465 ns` / `0 B` |
| `wide_selective_route` | `9,337` / `2,326 ns` / `1,521 B` | `8,300` / `2,153 ns` / `257 B` | `6,472` / `1,263 ns` / `0 B` | `5,675` / `1,189 ns` / `725 B` | `3,778` / `629 ns` / `256 B` | `3,675` / `593 ns` / `256 B` | `8,200` / `1,190 ns` / `0 B` |
| `map_and_strings` | `25,061` / `8,986 ns` / `1,637 B` | `22,689` / `7,093 ns` / `213 B` | `14,311` / `4,528 ns` / `0 B` | `16,250` / `5,264 ns` / `1,559 B` | `10,657` / `3,656 ns` / `864 B` | `10,527` / `3,752 ns` / `864 B` | `33,071` / `5,323 ns` / `0 B` |

![4-Way Protobuf Benchmark Chart](charts/protobuf_3way.svg)

## Architectural Analysis & Buffa Insights for Zed

- **Google C/C++ Protobuf**: `StockHeap` incurs heavy per-message heap traffic (`70`
  allocations / `2,704 B` on `deep_nested_tree`; `19` allocations / `24,544 B` on
  `packed_varints`). `StockArena` eliminates repeated-field and submessage heap allocs
  (`0 B` on `packed_varints` and `deep_nested_tree`).
- **Wolaz Protobuf**: Achieves `0.00 B/op` heap across all 5 workloads and leads
  serialization on 4 of 5 workloads (`telemetry_flat`, `packed_varints`,
  `deep_nested_tree`, `wide_selective_route`). On `packed_varints` deserialization,
  Wolaz's two-pass `count_packed` scan executes `98,265` retired instructions — which
  both **Zed (`83,061`, `1.18x` faster)** and all three `buffa` modes
  (`32,448`–`35,415`) beat.
- **Rust `buffa` (`v0.9.2`)**: Leads **all 5 deserialize workloads** in retired
  instructions (`telemetry_flat` `2,101` at `0.00 B/op`, `packed_varints` `32,448`,
  `deep_nested_tree` `16,112` at `960 B/op`, `wide_selective_route` `3,675`,
  `map_and_strings` `10,527`) and edges out Wolaz on `map_and_strings` serialize
  (`1,974` vs `1,997` at `0.00 B/op`). Five concrete Buffa techniques map directly to
  `zedc` compiler/language improvements:
  1. **Tail-sentinel precondition hoisting (`for_each_packed_varint`)**: checking
     `payload[len - 1] < 0x80` once at loop entry eliminates per-element bounds and EOF
     checks inside packed varint loops, with an inline 1–2-byte fast path.
  2. **Split inline/out-of-line varint decoding**: inlining only the 1-byte `< 0x80`
     check (`#[inline]`) while keeping multibyte decode out-of-line (`#[inline(never)]`)
     avoids I-cache bloat in field-dispatch switches, while force-inlining packed loops.
  3. **External stack-inline `SizeCache` (`[MaybeUninit<u32>; 16]`)**: O(n) two-pass
     framing with `0 B` heap for `<= 16` nested submessages and zero hidden struct fields.
  4. **Single-monomorphization contiguous `EncodeSink` cursor**: pre-sizes once and
     writes into a single contiguous slice cursor without per-field capacity checks.
  5. **Zero-copy `MessageView<'a>` & `LazyMessageView<'a>`**: borrows `&str`/`&[u8]`
     directly from the input buffer and defers nested submessages (`-69.4%` heap on
     `deep_nested_tree`: `3,136 B -> 960 B`).
- **Zed (`90b7d4a71`)**: Pure-leaf bounded `i64`-unboxed domains, scalar-cursor reverse
  encoding, Perceus `RC=1` in-place mutation (`0.00 B/op` heap across all 10/10 ops),
  hotness leaf inlining, and symbolic loop BCE beat Wolaz on `packed_varints` decode
  (`83,061` vs `98,265`, `1.18x`) and beat both Google Heap (`9,337`) and Google Arena
  (`8,300`) on `wide_selective_route` decode (`8,200` insns / `336.58 MB/s` / `0 B`).

## Reproducing

```bash
# Build & test Rust buffa + Zed (Core-0 PMU + 4-way parity):
make -C benchmarks/protobuf_3way ZEDC=/path/to/zedc CARGO="cargo +nightly-2026-11-18-x86_64-unknown-linux-gnu" test

# Regenerate pure-Zed SVG chart:
make -C benchmarks/protobuf_3way ZEDC=/path/to/zedc chart

# Full 4-way benchmark + 60/60 wire interop:
ZEDC=/path/to/zedc benchmarks/protobuf_3way/build_and_run.sh
```
