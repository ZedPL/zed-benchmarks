# `subbyte_int_pack`

Sub-byte and exact-range integer telemetry frame bitfield packing, unpacking, CRC-6/ITU validation, and signed delta aggregation across `N` frames.

## Workload

- **32-bit telemetry frame layout**:
  - `[31..28]`: 4-bit unsigned opcode (`int[0..=15]`)
  - `[27..16]`: 12-bit unsigned device ID (`int[0..=4095]`)
  - `[15..6]`: signed 10-bit two's-complement delta (`int[-512..=511]`)
  - `[5..0]`: 6-bit CRC-6/ITU (`0x03`) over the 26-bit payload (`int[0..=63]`)
- **Frame loop (`default N = 65536`)**: Generates deterministic telemetry fields via a 31-bit LCG (`seed = 5150`), packs each frame with CRC-6, injects a 1-bit flip every 17th frame to exercise CRC rejection, unpacks and sign-extends the 10-bit delta, applies per-opcode scale and signed 4-bit bias (`int[-8..=7]`), accumulates odd parity and signed net delta, and folds a 56-bit rolling checksum `chk`.
- **Output**: Single canonical line:
  `frames=<N> valid=<valid> corrupt=<corrupt> parity=<parity> net=<net_delta> chk=<14-hex>`

## Implementations

- `zed/main.zed`: Pure Zed (`PortCaps = []` on all compute helpers, stdout-only `main`) using exact sub-byte/bounded integer types (`int[0..=15]`, `int[-8..=7]`, `int[-512..=511]`, `int[0..=63]`, `int[0..=4095]`) and `S0`-foldable constant lookup maps.
- `c/main.c`: Clean, idiomatic modular C11 baseline compiled with `gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -lm`.

## Usage

```bash
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 c/main.c -lm -o subbyte_int_pack_c
./subbyte_int_pack_c 65536

zedc build --opt release zed/main.zed -o subbyte_int_pack_zed
./subbyte_int_pack_zed 65536
```
