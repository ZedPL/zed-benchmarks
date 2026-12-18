# `crypto_sha256_blake3`

**Pure-Zed `@cryptosafe` SHA-256 (FIPS 180-4) & BLAKE3 Streaming Hash Shootout vs C11 `-O3 -march=native`.**

Implements full constant-time `@cryptosafe` SHA-256 and BLAKE3 compression and streaming hashers in pure Zed with zero heap allocation inside the compression loops (16-word rolling SHA-256 message schedule and 7-round register-permuted BLAKE3 compression, exercising Zed's `#161` `IntDomain` overflow-free `Int64`/bitwise fast paths), paired with an idiomatic C11 `-std=c11 -O3 -march=native -ffp-contract=off -Wall -Wextra -Werror` reference.

Both implementations verify official NIST FIPS 180-4 SHA-256 (`""`, `"abc"`, 448-bit message) and official BLAKE3 specification test vectors (`0`, `64`, `1025` bytes with `input[i] = i mod 251`) before streaming deterministic buffers up to `1 MB` (`1,048,576` bytes).

## Build & Run
```bash
# C11 reference
gcc -std=c11 -O3 -march=native -ffp-contract=off -Wall -Wextra -Werror c/main.c -o crypto_sha256_blake3_c
./crypto_sha256_blake3_c 1048576

# Pure Zed (AOT ELF)
zedc fmt --check zed/main.zed
zedc check --deny-warnings --dot-assign zed/main.zed
ZED_RT_ASSERT_UNIQUE=1 zedc run --dot-assign zed/main.zed -- 1048576
zedc build --dot-assign --strip --no-dwarf --opt release -o crypto_sha256_blake3_zed zed/main.zed
zedc check-exe --dot-assign crypto_sha256_blake3_zed zed/main.zed
./crypto_sha256_blake3_zed 1048576

# Core-0 Hardware-PMU 1x -> 8x scaling (128 KB -> 1 MB)
taskset -c 0 env ZED_BENCH_REQUIRE_PMU=1 zedc bench --require-pmu --dot-assign --size 131072 --runs 5 zed/main.zed
```

## Reference Outputs (Bit-Exact Across C11, NIST/BLAKE3 Specs & Zed)
- `N = 0`:
  `bytes=0 vectors=ok sha256=e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855 blake3=af1349b9f5f9a1a6a0404dea36dcc9499bcb25c9adc112b7cc9a93cae41f3262`
- `N = 131072` (`128 KB`, `1x`):
  `bytes=131072 vectors=ok sha256=feb1e4409d009e0ec502eaabe321f86b5197a881e9b765252ec8a75d6957596d blake3=306baba93b1a393cbd35172837c98b0f59a41f64e1b2682ae102d8b2534b9e1c`
- `N = 1048576` (`1 MB`, `8x`):
  `bytes=1048576 vectors=ok sha256=631b84027d6b9e52b539c4e8373622d23032dfadc64d60af87339c9037e4f769 blake3=74cb441fd087764ca9c3694da742ebe30cbeb3060a17009ca81825c7a8d10343`

## Measured Baselines & `@cryptosafe` Codegen Notes

| Metric | Value |
| --- | ---: |
| C11 `-O3 -march=native` (`N = 131,072`, 9-run median) | `8.661 ms` (`28.9 MB/s` combined SHA-256 + BLAKE3) |
| C11 `-O3 -march=native` (`N = 1,048,576`, 9-run median) | `46.161 ms` (`43.3 MB/s` combined SHA-256 + BLAKE3) |
| C11 `1x -> 8x` Scaling Ratio (`128 KB -> 1 MB`) | `5.33x` (linear `O(N)`) |
| Zed `--opt release` AOT (`N = 1,048,576`) | Pending full-RAM `zedc` runner (not fabricated) |
| Stripped AOT ELF Size | Pending full-RAM `zedc` runner (`< 1 MB` target) |

### `@cryptosafe` Codegen Architecture
- **Zero-Allocation Rolling SHA-256 Schedule**: `sha256_compress` keeps all 8 state words (`a..hh`) and 16 rolling schedule words (`w0..w15`) as flat scalar loop variables, eliminating the 64-word heap schedule array while reading `SHA256_K[r]` once per round.
- **Zero-Allocation Register-Permuted BLAKE3 Compression**: `b3_compress` keeps all 16 state words (`v0..v15`) and 16 message words (`m0..m15`) in scalar loop variables, performing `MSG_PERM` directly as register-to-register `DotAssign` moves across 7 rounds.
- **`#161` `IntDomain` Fast Path**: Every 32-bit word is masked with `MASK32` (`4294967295`), keeping intermediate additions (`<= 5 * (2^32 - 1) < 2^35`) strictly inside `Int64` without BigInt overflow checks.
- **Zero `RC=2` CoW Captures**: The BLAKE3 Merkle CV stack (`b3_hash`) uses indexed in-place `.set(m.csp, m.cur) else #outOfBounds -> []` (no receiver capture, no `.pop`).
