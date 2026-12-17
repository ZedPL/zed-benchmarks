# `codec_packet_roundtrip`

Structured binary packet parse, validation, transformation, and re-encoding benchmark over `N` deterministic frames, comparing idiomatic C (`gcc -O3 -march=native -flto`) against idiomatic Zed (`zedc build --dot-assign --strip --opt release`).

## Workload Specification

Each frame `idx` in `0..N` is generated deterministically from a 31-bit Park-Miller-style LCG (`SEED = 123456789`, `MUL = 1103515245`, `INC = 12345`, `MASK = 2^31 - 1`) into a fixed-capacity byte buffer:

- **Wire header (14 bytes):**
  - Magic bytes: `0x5A, 0x45, 0x44, 0x50` (`"ZEDP"`)
  - Protocol version: `u8` (`1`)
  - Flags: `u8` (bitmask `0x00..=0x07`)
  - Sequence number: `u32_le` (`idx`)
  - Payload length: `u16_le` (`1..=48` bytes)
  - Header XOR checksum: `u8` (XOR of header bytes `0..12`)
  - Reserved pad byte: `u8` (`0x00`)
- **Payload:** `payload_len` deterministic bytes (`1..=48`).
- **Trailer (2 bytes):** `u16_le` CRC-16/CCITT-like rolling checksum over header + payload.
- **Fault injection:** Deterministic malformed frames (~9% of frames: bad magic, unsupported version, truncated length, bad header XOR, or bad trailer CRC) are rejected cleanly and folded into the running checksum via `checksum = (checksum * 31 + 1) & 0x7FFFFFFF`.
- **Valid frame roundtrip:** Valid frames increment `version` to `2`, set an ACK flag bit, XOR-mask payload bytes with `(seq & 0xFF)`, recompute header XOR and trailer CRC, re-encode into the output buffer, and fold every emitted byte into the running 31-bit checksum.

Both C and Zed reuse pre-allocated wire and payload buffers across all `N` frames (in Zed, via Perceus `RC == 1` unique-owner in-place updates).

## Build & Run

```bash
# C baseline (idiomatic C11)
gcc -O3 -march=native -flto -Wall -Wextra -Werror \
  codec_packet_roundtrip.c -o codec_packet_roundtrip_c
./codec_packet_roundtrip_c 4096

# Zed (canonical format, strict static check, zero external ports, stripped AOT ELF)
zedc fmt --check codec_packet_roundtrip.zed
zedc check --deny-warnings --dot-assign codec_packet_roundtrip.zed
zedc ports codec_packet_roundtrip.zed
zedc build --dot-assign --deny-warnings --strip --opt release \
  -o codec_packet_roundtrip_zed codec_packet_roundtrip.zed
zedc check-exe --dot-assign codec_packet_roundtrip_zed codec_packet_roundtrip.zed
./codec_packet_roundtrip_zed 4096

# 4-way parity (interpreter vs --opt off vs --opt release vs stripped AOT ELF)
zedc run --dot-assign --diff-interp codec_packet_roundtrip.zed -- 4096
```

## Exact Cross-Language Parity Checksums

| `N` | Canonical `stdout` (Bit-for-Bit Identical Across C & Zed) |
| ---: | :--- |
| `64` | `frames=64 valid=59 invalid=5 bytes=2592 checksum=1651675523` |
| `512` | `frames=512 valid=466 invalid=46 bytes=20907 checksum=1483780248` |
| `4096` | `frames=4096 valid=3731 invalid=365 bytes=167832 checksum=1549258651` |
| `50000` | `frames=50000 valid=45541 invalid=4459 bytes=2049282 checksum=588066741` |
| `400000` | `frames=400000 valid=364327 invalid=35673 bytes=16394652 checksum=2075359547` |

## Hardware-PMU `1x -> 8x` Scaling & Measurements

Measured via Linux `perf_event_open` (`PERF_COUNT_HW_INSTRUCTIONS`, median of 3 runs, `ZED_BENCH_REQUIRE_PMU=1`):

| Implementation | Stripped ELF | `N = 50,000` Wall / Insns / RSS | `N = 400,000` Wall / Insns / RSS | `8x / 1x` Insns |
| :--- | ---: | :--- | :--- | ---: |
| C (`gcc -O3 -march=native -flto`) | 14,488 B | 574.1 ms / 304,618,035 / 0 KiB* | 4,060.8 ms / 2,436,158,660 / 0 KiB* | `7.9974x` |
| Zed (`zedc --strip --opt release`) | 323,656 B | 1,386.1 ms / 3,822,039,691 / 444 KiB | 10,725.5 ms / 30,575,072,219 / 444 KiB | `7.9997x` |

\*Stack-only C buffers stay below the kernel `wait4` `ru_maxrss` accounting floor; Zed peak RSS remains flat at 444 KiB across the 8x workload increase, confirming `O(1)` working memory via Perceus `RC == 1` buffer reuse.

### Post-Wave `#64` Refresh (`zedc 83cb0a68a039`, Core-0 PMU, `N = 50,000`)

Re-measured pinned on Core-0 (`ZED_BENCH_REQUIRE_PMU=1 ZED_RT_ASSERT_UNIQUE=1`):
- **Stripped Zed ELF:** `273,904 B` (`-15.4%` vs `323,656 B` baseline, `< 1 MB`)
- **Retired Instructions (`N = 50,000`):** `3,754,108,762` (`-1.8%` vs `3,822,039,691`, `3.18` IPC)
- **Peak RSS:** `296 KiB` (`-33.3%` vs `444 KiB`)
- **Output Parity:** `frames=50000 valid=45541 invalid=4459 bytes=2049282 checksum=588066741` (bit-for-bit identical to C11 `-O3`)
