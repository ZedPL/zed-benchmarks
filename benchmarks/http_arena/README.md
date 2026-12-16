# HttpArena Pure-Zed Multi-Protocol Benchmark Suite

Complete, offline, bit-identical cross-language HttpArena benchmark suite comparing the **pure-Zed multi-protocol network stack** (`zed/net/`, originally from `ZedPL/zedc`'s `zed/lib/net/`) against idiomatic **C11 (`gcc -O3 -march=native -flto`)** and **safe Rust (`#![forbid(unsafe_code)]`, `rustc -C opt-level=3 -C target-cpu=native -C lto`)** across **all 15 HttpArena categories**.

## Covered HttpArena Categories (15 Workloads Across 5 Protocols)

| # | Category ID | Protocol | Description | Reqs/Iter |
| ---: | --- | --- | --- | ---: |
| 1 | `h1_plaintext` | HTTP/1.1 | Plaintext `/baseline11?a=10&b=32` keep-alive query-sum dispatch | 1 |
| 2 | `h1_json` | HTTP/1.1 | RFC 8259 JSON serialization (`GET /json` -> `{"message":"Hello, World!"}`) | 1 |
| 3 | `h1_pipeline` | HTTP/1.1 | 16-deep keep-alive HTTP/1.1 pipeline (GET/POST/JSON/DB mix) | 16 |
| 4 | `h1_chunked_upload` | HTTP/1.1 | Chunked `Transfer-Encoding` streaming upload (256 B) + IEEE CRC-32 | 1 |
| 5 | `h1_multipart` | HTTP/1.1 | Streaming `multipart/form-data` 2-part upload (192 B) + CRC-32 | 1 |
| 6 | `h1_gzip` | HTTP/1.1 | Content-negotiated RFC 1952 GZIP / RFC 1951 DEFLATE compression | 1 |
| 7 | `h1_static_etag` | HTTP/1.1 | Path-confined `/static/*` serving with strong `ETag` & `304 Not Modified` | 2 |
| 8 | `h1_db_queries` | HTTP/1.1 | Deterministic `ArenaDb` single-row (`/db/7`) + 10-row `/queries` JSON | 2 |
| 9 | `h1_db_updates` | HTTP/1.1 | Stateful 10-row read-modify-write `/updates?id=1&queries=10` | 1 |
| 10 | `h1_routing` | HTTP/1.1 | Parameterized route dispatch (`GET /users/:id/posts/:post_id`) + `404 Not Found` | 2 |
| 11 | `h1_headers` | HTTP/1.1 | Case-insensitive header parsing, cookie + custom header echo (`GET /headers`) | 1 |
| 12 | `h2_multiplex` | HTTP/2 | 8 multiplexed RFC 9113 streams + RFC 7541 HPACK (dynamic + Huffman) | 8 |
| 13 | `h3_quic` | HTTP/3 / QUIC | 4 QUIC 1-RTT short-header packets + STREAM + RFC 9114 H3 + RFC 9204 QPACK | 4 |
| 14 | `grpc_h2` | gRPC | 3 multiplexed gRPC streams (unary + client-stream + server-stream) + Protobuf + trailers | 3 |
| 15 | `ws_room` | WebSocket | RFC 6455 SHA-1/Base64 `101` Upgrade + 4 masked frames + 4-member room broadcast | 5 |

## Pure-Zed Architecture & Standalone ELF Budget (`< 1 MB`)

All pure-Zed protocol modules live under `zed/net/` (`PortCaps = []`) and are compiled with least-privilege per-unit grants declared in `zed/zed.manifest`:

- `zed/main.zed` (`grants: stdio, clock`): all 11 HTTP/1.1 categories (`< 1 MB` stripped AOT ELF)
- `zed/h2_main.zed` (`grants: stdio, clock`): HTTP/2 multiplexed + HPACK (`< 1 MB` stripped AOT ELF)
- `zed/h3_main.zed` (`grants: stdio, clock`): HTTP/3 + QPACK over QUIC 1-RTT (`< 1 MB` stripped AOT ELF)
- `zed/grpc_main.zed` (`grants: stdio, clock`): gRPC unary & streaming + Protobuf (`< 1 MB` stripped AOT ELF)
- `zed/ws_main.zed` (`grants: stdio, clock`): RFC 6455 WebSocket upgrade + frames + room (`< 1 MB` stripped AOT ELF)
- `zed/serve_main.zed` (`grants: stdio, port(Socket)`): capability-gated live loopback TCP server (`< 1 MB` stripped AOT ELF)

## Production & Tuned Entry Definitions (`Containerfile`)

- **Production Profile (`PROFILE=production`)**: Single stripped standalone `< 1 MB` AOT ELF (`http-arena-server`), least-privilege `zed.manifest` grants (`stdio, port(Socket)` only), zero DWARF debug lines, zero host RPATHs, zero compiler symbols.
- **Tuned Profile (`PROFILE=tuned`)**: Share-nothing multi-worker deployment pinned 1-to-1 onto physical cores (`taskset -c 0-(k-1)`) with `SO_REUSEPORT` / independent per-core worker processes and 64-deep HTTP/1.1 pipeline support.

## Quick Start

```bash
# Build, verify 45/45 exact FNV-1a checksum parity (Zed == C == Rust), run Core-0 PMU + 1x->8x scaling + 1..16 core scaling, and render Seaborn charts:
ZED_BENCH_REQUIRE_PMU=1 zedc run --dot-assign scripts/run_http_arena.zed -- \
  --out results/http_arena.json --report HTTP_ARENA_REPORT.md

# Regenerate Seaborn charts from an existing JSON (zero warnings):
uv run --with matplotlib --with seaborn python3 -W error scripts/plot_http_arena.py --json results/http_arena.json --out-dir charts
```
