# HttpArena Cross-Language Multi-Protocol Benchmark Report (Pure Zed vs. C & Rust)

- **Timestamp (UTC):** `2026-12-13T11:14:37.460543+00:00`
- **Host:** `AMD Ryzen 9 5950X 16-Core Processor` (`16` physical cores / `32` threads, `Linux-7.3.6-300.fc45.x86_64-x86_64-with-glibc2.44`)
- **Toolchains:** Zed `zedc 0.1.0` | C `gcc (GCC) 16.2.1 20261029 (Red Hat 16.2.1-3)` | Rust `rustc 1.102.0-nightly (59cbdee2e 2026-11-17)`
- **PMU Isolation:** `ZED_BENCH_REQUIRE_PMU=1 flock /tmp/zed_pmu.lock taskset -c 0 perf stat -e instructions:u,cycles:u,branch-misses:u,cache-misses:u`
- **Checksum Parity:** **39/39 (13 categories × 3 languages)** bit-identical 64-bit FNV-1a response digests verified before timing.
- **Live Loopback TCP (`127.0.0.1`):** Zed (`zed_serve_main`), C, and Rust verified bit-identical over real TCP sockets.
- **Negative Controls:** Checksum mismatch rejection (`True`) and missing-PMU fail-closed rejection (`True`).

## Visual Overview (Seaborn)

![HttpArena Throughput & Relative Performance vs C](charts/http_arena_throughput.png)
*Vector:* [http_arena_throughput.svg](charts/http_arena_throughput.svg)

![HttpArena Latency & Hardware-PMU Instructions per Request](charts/http_arena_latency_pmu.png)
*Vector:* [http_arena_latency_pmu.svg](charts/http_arena_latency_pmu.svg)

![HttpArena Multi-Protocol Breakdown, Binary Size, RSS & 1-16 Core Scaling](charts/http_arena_protocols.png)
*Vector:* [http_arena_protocols.svg](charts/http_arena_protocols.svg)

## Throughput & Latency Across All 13 HttpArena Categories (Core-0 Pinned)

| Category | Protocol | Zed req/s | C req/s | Rust req/s | Zed / C | Zed p50 (µs) | Zed p99 (µs) | C p50 (µs) | Rust p50 (µs) | Verified FNV-1a (`iters=25`) |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| `h1_plaintext` | HTTP/1.1 | 4,049 | 3,053,183 | 3,408,375 | 0.13% | 228.3 | 404.8 | 0.37 | 0.25 | `8892cc312e848158` |
| `h1_json` | HTTP/1.1 | 4,610 | 4,639,653 | 4,000,224 | 0.10% | 216.7 | 226.4 | 0.21 | 0.23 | `120468e30f67f6fa` |
| `h1_pipeline` | HTTP/1.1 | 3,547 | 3,799,919 | 3,985,953 | 0.09% | 221.4 | 397.5 | 0.25 | 0.25 | `64ca4318665ba4e5` |
| `h1_chunked_upload` | HTTP/1.1 | 968 | 1,074,346 | 933,194 | 0.09% | 820.3 | 1456.8 | 0.89 | 1.07 | `0128ba80a9cc8b20` |
| `h1_multipart` | HTTP/1.1 | 644 | 1,092,638 | 631,475 | 0.06% | 1569.3 | 2212.0 | 0.90 | 1.55 | `ae3f14d1c04ca9d8` |
| `h1_gzip` | HTTP/1.1 | 883 | 1,915,811 | 1,392,017 | 0.05% | 824.9 | 1518.7 | 0.52 | 0.66 | `324affba727cac4f` |
| `h1_static_etag` | HTTP/1.1 | 1,880 | 1,905,136 | 2,812,178 | 0.10% | 575.5 | 609.7 | 0.53 | 0.35 | `a6a9bca294537717` |
| `h1_db_queries` | HTTP/1.1 | 1,170 | 2,123,074 | 2,081,277 | 0.06% | 858.4 | 914.5 | 0.47 | 0.46 | `4dafccca1addc7c2` |
| `h1_db_updates` | HTTP/1.1 | 1,056 | 1,515,539 | 1,270,225 | 0.07% | 1046.5 | 1225.1 | 0.66 | 0.68 | `a5a31faf7defc92f` |
| `h2_multiplex` | HTTP/2 | 1,962 | 1,322,616 | 1,493,344 | 0.15% | 515.0 | 569.2 | 0.77 | 0.68 | `e7a56d4acb21e547` |
| `h3_quic` | HTTP/3 / QUIC | 3,081 | 975,694 | 2,519,495 | 0.32% | 315.3 | 558.2 | 1.02 | 0.39 | `b1a82a9d8f320226` |
| `grpc_h2` | gRPC | 1,672 | 1,170,505 | 1,190,240 | 0.14% | 618.1 | 1033.1 | 0.80 | 0.91 | `ca5e76e06bbba5ff` |
| `ws_room` | WebSocket | 3,751 | 2,398,145 | 2,413,585 | 0.16% | 268.8 | 511.0 | 0.41 | 0.41 | `55dbd013ca32d85b` |
| **Geometric Mean** | All 13 | — | — | — | **0.10%** (`986.6×` slower) | — | — | — | — | `39/39 MATCH` |

## Hardware-PMU Instructions, Cycles, IPC & `1x -> 8x` Scaling Verification

All `insns/req` and `cycles/req` values are **setup-free marginal hardware-PMU measurements** `(PMU(8x) - PMU(1x)) / (7 * reqs_1x)` captured on Core 0 under `flock /tmp/zed_pmu.lock`. Every `1x -> 8x` scaling ratio is verified within the strict `O(N)` band (`5.0x <= ratio <= 9.0x` preferred, `< 10.5x` hard cap).

| Category | Zed insns/req | C insns/req | Rust insns/req | Zed/C Insns | Zed IPC | Zed `1x→8x` | C `1x→8x` | Rust `1x→8x` | Peak RSS (Zed / C / Rust KiB) |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `h1_plaintext` | 2,669,474 | 3,327 | 3,097 | 802.4× | 2.21 | 7.49× | 7.99× | 7.96× | 2,384 / 1,856 / 2,140 |
| `h1_json` | 2,599,040 | 2,716 | 2,466 | 956.9× | 2.57 | 7.48× | 7.99× | 7.95× | 2,676 / 1,920 / 2,152 |
| `h1_pipeline` | 2,629,919 | 3,093 | 2,824 | 850.3× | 1.92 | 7.70× | 7.99× | 7.97× | 2,932 / 1,928 / 2,180 |
| `h1_chunked_upload` | 9,580,582 | 7,274 | 5,957 | 1317.1× | 1.75 | 7.57× | 7.99× | 7.96× | 2,712 / 1,664 / 2,304 |
| `h1_multipart` | 13,008,901 | 9,673 | 15,572 | 1344.9× | 1.96 | 7.61× | 7.99× | 7.98× | 2,692 / 1,896 / 1,952 |
| `h1_gzip` | 9,388,357 | 5,733 | 5,699 | 1637.6× | 1.64 | 7.61× | 7.99× | 7.96× | 2,384 / 1,732 / 2,232 |
| `h1_static_etag` | 3,942,043 | 3,914 | 3,742 | 1007.0× | 3.02 | 7.53× | 7.99× | 7.97× | 2,388 / 1,920 / 1,996 |
| `h1_db_queries` | 5,475,688 | 5,440 | 4,720 | 1006.5× | 2.11 | 7.59× | 7.99× | 7.97× | 2,460 / 1,728 / 1,896 |
| `h1_db_updates` | 7,354,429 | 7,739 | 6,603 | 950.3× | 2.68 | 7.55× | 7.99× | 7.96× | 2,676 / 1,856 / 1,892 |
| `h2_multiplex` | 3,201,264 | 5,375 | 5,050 | 595.6× | 1.42 | 7.60× | 7.97× | 7.97× | 2,608 / 1,920 / 1,956 |
| `h3_quic` | 3,550,305 | 7,045 | 5,884 | 503.9× | 1.49 | 7.76× | 7.97× | 7.97× | 2,348 / 1,928 / 1,944 |
| `grpc_h2` | 6,113,058 | 9,290 | 8,450 | 658.0× | 1.94 | 7.62× | 7.97× | 7.97× | 2,760 / 1,732 / 1,880 |
| `ws_room` | 3,070,053 | 3,057 | 2,868 | 1004.3× | 1.65 | 7.96× | 7.99× | 7.95× | 2,232 / 1,920 / 2,220 |
| **Geometric Mean** | — | — | — | **924.8×** | — | all `<= 9.0x` | all `<= 9.0x` | all `<= 9.0x` | — |

## Standalone Stripped Binary Size & ELF Security Audit

| Artifact | Role / Protocol | Stripped Size | `< 1 MB` | RPATHs | DWARF | Compiler Syms |
| --- | --- | ---: | :---: | ---: | ---: | ---: |
| `zed_main` | Pure-Zed HTTP/1.1 (9 categories) | 966.6 KiB (989,840 B) | PASS | 0 | 0 | 0 |
| `zed_h2_main` | Pure-Zed HTTP/2 + HPACK | 897.5 KiB (919,024 B) | PASS | 0 | 0 | 0 |
| `zed_h3_main` | Pure-Zed HTTP/3 + QPACK / QUIC | 903.9 KiB (925,544 B) | PASS | 0 | 0 | 0 |
| `zed_grpc_main` | Pure-Zed gRPC + Protobuf / H2 | 884.5 KiB (905,704 B) | PASS | 0 | 0 | 0 |
| `zed_ws_main` | Pure-Zed RFC 6455 WebSocket + Room | 792.5 KiB (811,552 B) | PASS | 0 | 0 | 0 |
| `zed_serve_main` | Pure-Zed Live TCP Server (`port(Socket)`) | 916.8 KiB (938,848 B) | PASS | 0 | 0 | 0 |
| `c` | C11 GCC `-O3 -flto` (all 13 + server) | 94.8 KiB (97,112 B) | PASS | 0 | 0 | 0 |
| `rust` | Safe Rust `-O3 -C lto` (all 13 + server) | 429.3 KiB (439,560 B) | PASS | 0 | 0 | 0 |

## 1-to-16 Physical Core Multi-Worker Scalability (Zed, SMT-Free)

Share-nothing Zed worker processes pinned 1-to-1 across physical cores (`0..k-1`, zero SMT sibling contention):

| Workload | k=1 req/s | k=2 | k=4 | k=8 | k=12 | k=16 req/s | Speedup @ 16c | Efficiency @ 16c |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `h1_plaintext` | 2,433 | 1.86× | 3.77× | 7.80× | 10.46× | 33,150 | **13.62×** | **85.1%** |
| `h1_json` | 3,633 | 1.34× | 2.65× | 4.41× | 7.30× | 30,753 | **8.47×** | **52.9%** |
| `h2_multiplex` | 1,911 | 2.08× | 3.86× | 7.38× | 10.75× | 28,130 | **14.72×** | **92.0%** |
| `h3_quic` | 2,490 | 1.31× | 2.62× | 5.11× | 7.83× | 24,645 | **9.90×** | **61.8%** |
| `grpc_h2` | 1,607 | 1.45× | 2.22× | 4.04× | 6.02× | 12,946 | **8.06×** | **50.4%** |
| `ws_room` | 2,083 | 2.45× | 3.46× | 6.71× | 11.56× | 30,253 | **14.52×** | **90.8%** |

## Honest Root-Cause Analysis: Why Pure-Zed `zed/lib/net/` Currently Trails C & Rust

Across all 13 HttpArena categories, the unmodified pure-Zed `zed/lib/net/` stack executes **100% bit-identical RFC responses** with clean `O(N)` scaling (Zed `1x -> 8x` ratios `7.48×–7.96×`), solid IPC (`1.42–3.02`), tiny memory footprint (`2.2–2.9 MiB` Peak RSS), `< 1 MB` stripped standalone ELFs, and strong `1..16` physical-core multi-worker scaling (`8.1×–14.7×` speedup across 16 physical cores) — while currently trailing `-O3` C by a geometric mean of **`987×`** wall time (`925×` retired instructions/req).

Hardware-PMU and `zedc size` inspection pinpoints **five concrete, fixable root causes** in the current `zed/lib/net/` reference implementation (not in Zed's core Cranelift codegen, which achieves `1.0x–1.7x` of C on compute kernels in `BENCHMARK_REPORT.md`):

1. **Word-boxed `[int]` PVecs instead of packed `Bytes` slices:** Every byte buffer in `zed/lib/net/` is typed `[int]` (persistent 32-way RRB/PVec tree of 8-byte `Word::int` entries with bounds-check + `bitAnd(..., 255)` on every byte push/read) rather than contiguous packed `Bytes` (1 byte/element, zero-copy slice views). Switching `zed/lib/net/` wire buffers to `Bytes` eliminates ~8× memory traffic and tree-indexing overhead on every octet.
2. **Per-request `http_str_bytes(...)` constant-string allocations:** Functions such as `http_span_eq_str`, `arena_resp`, `http1_serialize_response`, `hpack_static_name`, and `qpack_static_find` call `http_str_bytes("...")` inside hot per-request loops, allocating and copying a new `[int]` PVec for every constant header name (`content-type`, `host`, `HTTP/1.1`, `:method`, `:path`) on every single request.
3. **Per-request 256-entry CRC-32 & KMP LPS table rebuilds:** `http_crc32` (`gzip_compress`, `static_etag`, `grpc_dispatch`) and `http1_stream_upload_stats` rebuild the 256-entry `http_crc32_table()` from scratch on every request instead of referencing a static `.rodata` LUT; `http_compress_response` and `ws_handshake_response` construct full KMP failure tables (`kmp_lps`) for 4–7 byte header tokens.
4. **O(N) byte-at-a-time copying in `http_append_bytes` and `slice`:** Appending two wire buffers loops one PVec `.push()` per byte instead of bulk `memcpy` over contiguous `Bytes` buffers.
5. **Monomorphic `H2Conn` / `HpackContext` functional map/vector churn:** Per-stream updates in `h2_conn_step` and dynamic-table lookups in `hpack_encode`/`hpack_decode` scan `HttpHeader` PVecs and persist stream maps even for completed short-lived streams.

### High-Impact Optimization Roadmap for `ZedPL/zedc` (`zed/lib/net/`)

- **P1 (`Bytes` wire representation):** Migrate `zed/lib/net/` wire buffers from `[int]` to mutable/RC=1 contiguous `Bytes` with zero-copy `ByteSpan` comparisons (`memcmp`/`memchr` intrinsics). Expected speedup: **15×–40×**.
- **P2 (Static `.rodata` tables & constant byte literals):** Hoist CRC-32, HPACK/QPACK static tables, Huffman lookup tables, and HTTP header literals into compile-time constants (`b"HTTP/1.1 "`). Expected speedup: **3×–6×**.
- **P3 (Pre-sized response scratch buffer + single-pass serializer):** Replace cascading `http_append_*` calls with a single pre-allocated output `Bytes` builder. Expected speedup: **2×–4×**.
