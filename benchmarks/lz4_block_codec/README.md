# `lz4_block_codec`

Pure-Zed LZ4-style hash-table block compressor and streaming overlapping-match decompressor benchmarked against a bit-exact C11 `-O3 -march=native` reference.

## Workload

1. **Deterministic Payload (`N` bytes, default `65536`, clamped `16..=65536`):** Generates a structured 64-byte-record telemetry block (`Bytes` in Zed, `uint8_t *` in C11) combining repeating ASCII headers, periodic 12-byte run-length bursts (exercising overlapping `offset = 1` LZ4 matches), and LCG-mixed incompressible literal tails.
2. **LZ4 Block Compression (`lz4_compress`):** Uses a 4096-entry Knuth multiplicative hash table (`hash4(w) = ((w * 2654435761) >> 20) & 4095`) with standard LZ4 token/extended-length/16-bit-LE-offset framing (`MIN_MATCH = 4`, `LAST_LITERALS = 5`, `MFLIMIT = 12`, `MAX_OFFSET = 65535`). In Zed, all hash-table writes use Perceus `RC=1` in-place `.set` updates (`ht' = ht.set(h, pos) else #outOfBounds -> []`) with zero `RC=2` fallback captures.
3. **Streaming Decompression & Roundtrip Check (`lz4_decompress`):** Decodes literals and back-reference matches (including overlapping RLE copies where `offset < match_len`) into `[Byte]`, verifies byte-for-byte roundtrip equality (`ok=1`), and computes 32-bit FNV-1a digests over both the compressed stream (`comp_chk`) and decompressed output (`dec_chk`).

## Build & Run

```bash
# C11 reference (-O3 -march=native)
gcc -std=c11 -O3 -march=native -Wall -Wextra -Werror c/main.c -o lz4_block_codec_c
strip lz4_block_codec_c
./lz4_block_codec_c 65536

# Pure Zed typecheck, uniqueness check, and AOT build
zedc fmt zed/main.zed
zedc check --deny-warnings --dot-assign zed/main.zed
ZED_RT_ASSERT_UNIQUE=1 zedc run --dot-assign zed/main.zed -- 65536
zedc build --strip --no-dwarf --opt release --dot-assign zed/main.zed -o lz4_block_codec_zed
./lz4_block_codec_zed 65536

# Hardware-PMU scaling gate
ZED_BENCH_REQUIRE_PMU=1 zedc bench --require-pmu --dot-assign --size 65536 --runs 5 zed/main.zed
```

## Canonical Bit-Exact Output

| `N` (bytes) | `comp` (bytes) | `permille` | `ok` | `comp_chk` (FNV-1a-32) | `dec_chk` (FNV-1a-32) |
| ---: | ---: | ---: | ---: | --- | --- |
| `16` | `18` | `1125` | `1` | `d00a9689` | `1d36ed02` |
| `64` | `59` | `921` | `1` | `d46ac438` | `c49aec3e` |
| `1024` | `426` | `416` | `1` | `d0f98c74` | `656e5587` |
| `8192` | `2045` | `249` | `1` | `9fbca7f7` | `7952bce5` |
| `16384` | `3146` | `192` | `1` | `2d5819ed` | `cd9d8bfe` |
| `32768` | `5244` | `160` | `1` | `70c82940` | `512a9bde` |
| `65536` | `9340` | `142` | `1` | `bd2b73b8` | `8e75506a` |

## Benchmark Results (`1x -> 8x`)

- **C11 `-O3 -march=native` Stripped Binary Size:** `18,616 B` (`18.2 KB`, `< 1 MB`).
- **Zed Native AOT Binary Size & Timings:** Pending local `zedc` build-host execution (`zedc` and `perf` are not installed in the sandbox environment; no unmeasured Zed timings are reported).

| `N` (bytes) | C11 Cold CLI Median (ms) | C11 Compress (us) | C11 Compress (MB/s) | C11 Decompress (us) | C11 Decompress (MB/s) | Zed Native |
| ---: | ---: | ---: | ---: | ---: | ---: | --- |
| `8192` (`1x`) | `0.618` | `6.56` | `1,190.2` | `6.51` | `1,199.3` | pending `zedc` |
| `16384` (`2x`) | `0.797` | `13.49` | `1,158.3` | `13.74` | `1,136.8` | pending `zedc` |
| `32768` (`4x`) | `0.743` | `23.83` | `1,311.4` | `27.53` | `1,135.1` | pending `zedc` |
| `65536` (`8x`) | `0.798` | `50.31` | `1,242.2` | `54.31` | `1,150.7` | pending `zedc` |

- C11 `1x -> 8x` steady-state scaling: `7.67x` (compress), `8.34x` (decompress) — clean `O(N)` linear throughput.

## Compiler Optimization Gaps & Opportunities (`zedc`)

1. **Unaligned 32-bit `Bytes` Load Intrinsic (`read_u32_le`):** Pure Zed currently reconstructs 4-byte match keys via four `src[pos + k]` indexed reads plus shifts/multiplies. Lowering contiguous 4-byte `Bytes` reads (or a built-in `Bytes.readU32Le(pos)`) to a single x86-64 `mov eax, [rdi + rsi]` eliminates 3 bounds checks and 6 arithmetic ops per probe.
2. **Packed `u8` Element Storage for `[int[0..=255]]`:** Storing `[Byte]` as dense 1-byte elements (rather than 8-byte boxed/unboxed words) cuts L1 cache footprint by `8x` in both `lz4_compress` output and `lz4_decompress` sliding-window reads.
3. **Capacity-Reserved `[Byte]` & Bulk Literal/Match Copy:** Adding `Array.withCapacity(n)` or hoisting capacity checks out of `copy_src_literals` / `copy_comp_literals` / `copy_match_overlap` enables `memcpy`-speed literal runs and 8-byte wild-copy loops whenever `offset >= 8`.
4. **In-Place Hash Table Initialization (`Array.fill(4096, -1)`):** Replacing the 4096-iteration `push(-1)` loop with a single `memset` / `rep stosd` intrinsic eliminates fixed per-block setup overhead on small `N`.
