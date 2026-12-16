# `cryptosafe_chacha20`

Deterministic RFC 8439 ChaCha20 20-round ARX block mixing benchmark comparing an idiomatic modular C11 baseline (`gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -lm`) against a compiler-verified `@cryptosafe` pure-Zed implementation (`zedc build --dot-assign --strip --no-dwarf --opt speed`).

## Workload

- **CLI parameter `N`**: number of 64-byte ChaCha20 blocks (`counter = 1..=N`, clamped to `1..=5,000,000`).
  - `smoke_n = 1,024`
  - `bench_n = 200,000`
- **RFC 8439 §2.3.2 key & nonce**: block `0` (`counter = 1`) matches the standard RFC 8439 test vector.
- **Output format**: `blocks=<N> w0=<8-hex> w1=<8-hex> chk=<14-hex>\n`
  - `smoke_n = 1,024`: `blocks=1024 w0=efa94538 w1=abde382c chk=d46c42c9429d7c` (`sha256: 110faf59acc2b91781733d4ea5b89c13cee85acd67274484dd1bf5a2c7652bcc`)
  - `bench_n = 200,000`: `blocks=200000 w0=7349f5a2 w1=ad68c0b9 chk=d0e3620161c287` (`sha256: 3c7ed2c5699dbb26a5950a5d55cc071958ac2a09584302e0c03d1d4b10a9d063`)

## `@cryptosafe` Behavior Note

`run_blocks` is annotated with `@cryptosafe`, which enforces constant-time ARX execution (no secret-dependent branches or indexing) and intentionally disables `loop_record_sroa` and data-dependent fast-loop versioning under `--opt speed`.
