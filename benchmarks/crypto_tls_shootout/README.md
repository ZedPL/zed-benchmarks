# `@cryptosafe` Crypto Shootout (`benchmarks/crypto_tls_shootout`)

Apples-to-apples shootout benchmarking idiomatic pure-Zed `@cryptosafe` constant-time
implementations of **ChaCha20-Poly1305** (RFC 8439), **BLAKE3**, and **X25519** (RFC 7748)
against hand-written C11 (`gcc -O3 -march=native -std=c11`) under Core-0 hardware PMU.

![@cryptosafe Crypto Shootout](crypto_tls_shootout.svg)

## Workloads & Standards Verified

| ID | Primitive | Standard / Vector Gate (`vec_ok=1`) | `1x -> 8x` | Constant-Time Design |
|---|---|---|---|---|
| `w1` | ChaCha20-Poly1305 | RFC 8439 §2.8.2 AEAD | `256 -> 2,048` | 5x26-bit, `ct_select` |
| `w2` | BLAKE3 | Official empty-input root digest | `512 -> 4,096` | 7-round unboxed 16-word compress |
| `w3` | X25519 | RFC 7748 §6.1 + §5.2 | `8 -> 64` | 10-limb Ref10, `fe_cswap` |

## Build, Verify & Benchmark

```bash
make fmt-check          # Verify zedc fmt canonical style (0 drift)
make check              # Type-check with --deny-warnings --dot-assign (0 warnings)
make test               # Exact bit-for-bit C11 vs Zed parity (--test and full 8x)
make bench              # Core-0 hardware-PMU head-to-head (C11 vs Zed)
make scale              # Core-0 hardware-PMU 1x -> 8x scaling check
make neg                # Fail-closed negative controls (quad & alloc > 10.5x)
make chart              # Regenerate Okabe-Ito SVG via pure-Zed chart_svg
```

## Verified Bit-Exact Parity Outputs (`--test`)

Both C11 and Pure Zed (including `zedc run --dot-assign --diff-interp` 4-way differential parity
and `ZED_RT_ASSERT_UNIQUE=1`) produce identical output:

```text
w1_chacha20_poly1305 n=8 vec_ok=1 tag=97db9b4a2b8fca231ff1746a91b17559
w2_blake3 n=16 vec_ok=1 hash=1701bc722d7bc679739e7a950e3a362b8ce0dc08cb7271a70894acc2cfd1bdf0
w3_x25519 n=1 vec_ok=1 pub=422c8e7a6227d7bca1350b3e2bb7279f7897b87bb6854b783c60e80311ae3079
```

## Binary & Port Hygiene

| Binary | Stripped ELF | Compiler Syms | RPATHs | Ports (`leaks=0`) | `diff-interp` |
|---|---:|---:|---:|---|---|
| `crypto_zed` | `598,256 B` (`237344 B` (`< 1 MB`)) | `0` | `0` | `1` (`stdout`) | `PASS` (4-way) |
| `neg_controls` | `249,336 B` (`237344 B` (`< 1 MB`)) | `0` | `0` | `1` (`stdout`) | N/A |
| `chart_svg` | `237344 B` (`< 1 MB`) | `0` | `0` | `1` (`stdout`) | N/A |

## Core-0 Hardware-PMU Results (3-Run Median, `ZED_BENCH_REQUIRE_PMU=1`)

### Head-to-Head at `8x` Scale (C11 `-O3 -march=native` vs. Pure Zed `@cryptosafe`)

| Work | `N` | C11 Insn | Zed Insn | Insn x | C11 Cyc | Zed Cyc | Cyc x | IPC | RSS |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| `w1` | 2,048 | 7,202,487 | 1,183,219,229 | 164.28x | 2,581,395 | 276,099,376 | 106.96x | 4.29 | 416 KB |
| `w2` | 4,096 | 4,794,323 | 917,553,380 | 191.38x | 2,520,172 | 214,694,199 | 85.19x | 4.27 | 564 KB |
| `w3` | 64 | 96,387,122 | 9,807,668,423 | 101.75x | 27,392,187 | 2,643,991,719 | 96.52x | 3.71 | 640 KB |

### Linear Scaling Gate (`1x -> 8x`, `< 10.5x` Cap) & Negative Controls (`> 10.5x`)

| Workload | Scale (`1x -> 8x`) | `1x` Insn | `8x` Insn | Insn x | Cyc x | Gate |
|---|---|---:|---:|---:|---:|---|
| Zed `w1` ChaCha-Poly | `256 -> 2,048` | 148,901,528 | 1,183,219,229 | 7.95x | 7.80x | PASS |
| Zed `w2` BLAKE3 | `512 -> 4,096` | 115,190,519 | 917,553,380 | 7.97x | 7.82x | PASS |
| Zed `w3` X25519 | `8 -> 64` | 1,358,280,889 | 9,807,668,423 | 7.22x | 7.23x | PASS |
| Neg `alloc` | `32 -> 256` | 460,496 | 10,967,786 | 23.82x | 4.63x | REJECTED_OK |
| Neg `quad` | `64 -> 512` | 706,030 | 32,250,060 | 45.68x | 9.58x | REJECTED_OK |

## Key Findings

1. **Bit-exact RFC compliance & strict $O(N)$ scaling**: All three `@cryptosafe` primitives match
   official RFC 8439, BLAKE3, and RFC 7748 vectors and C11 outputs bit-for-bit, scaling at
   `7.22x–7.97x` instructions (`<= 8.0x`) with flat `416–640 KB` RSS under `ZED_RT_ASSERT_UNIQUE=1`.
2. **High IPC (`3.71–4.29`) with actionable SROA headroom**: Pure Zed executes with strong
   superscalar ILP, while the `85x–107x` cycle gap vs. C11 isolates a concrete compiler opportunity:
   unboxed SROA / register-scalarization for 10-to-16-field `@cryptosafe` structs (`CcState`,
   `B3State`, `Fe`) and native wrapping 32-bit arithmetic.
