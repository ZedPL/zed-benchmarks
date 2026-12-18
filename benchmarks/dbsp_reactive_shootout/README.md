# `dbsp_reactive_shootout` — DBSP Reactive & Incremental Streaming Shootout

Core-0 Hardware-PMU shootout (DOCS/TODO §9.5) comparing pure-Zed incremental DBSP Z-set circuits
(`O(|delta|)` per tick, `zed/main.zed`) against idiomatic C11 (`gcc -std=c11 -O3 -march=native`)
batch recomputation (`O(|S|)` per tick, `c/main.c`) across three canonical reactive operators:

1. **`w1_altneu_join` — Bilinear `AltNeu` Z-Set Equi-Join**: Maintains `J = A * B` over `S = 16,384`
   keys across `T = 512` ticks using DBSP's exact bilinear derivative
   `d(A * B) = dA * B_old + A_new * dB` in `O(|delta|)` per tick vs full `O(S)` batch recomputation.
2. **`w2_distinct` — Non-Linear Incremental `distinct`**: Maintains `distinct(I)` (count and key-sum
   of keys with weight `> 0`) under signed insertions and retractions via `H(z^-1(I), dI)` in
   `O(|delta|)` per tick vs full `O(S)` batch scan.
3. **`w3_rolling_window` — Rolling-Window Circuit (`I_W = integral(d - z^-W(d))`)**: Maintains a
   `W = 64`-tick sliding window over keyed values and signed weights with incremental active-key
   `distinct` via bounded-key `FlatI64` ring buffers in `O(|delta|)` per tick vs `O(W * D + S)` batch
   recomputation.

All pure-Zed arrays are pre-allocated once as unboxed `FlatI64` buffers and updated in place with
Perceus `RC == 1` `.set` (`else #outOfBounds -> []`, zero `RC == 2` fallback captures, zero heap
allocations per tick, verified under `ZED_RT_ASSERT_UNIQUE=1`).

## 1. Stripped AOT ELF Binary Sizes (`< 1 MB` Budget)

| Binary | Compiler / Flags | Stripped Size | `< 1 MB` Gate |
| :--- | :--- | ---: | :---: |
| `dbsp_c` | `gcc -std=c11 -O3 -march=native -Wall -Wextra -Werror` | `14,504 B` (`14.2 KB`) | PASS |
| `dbsp_zed` | `zedc build --strip --dot-assign` | `313,632 B` (`306.3 KB`) | **PASS** |

## 2. Core-0 Hardware-PMU Shootout: `1x -> 8x` Delta Scaling (`D = 8, 16, 32, 64`)

Measured on Core 0 (`taskset -c 0 ./pmu_run 5 ...`) via Linux `perf_event_open`
(`PERF_COUNT_HW_INSTRUCTIONS`, `PERF_COUNT_HW_CPU_CYCLES`, `CLOCK_MONOTONIC`) with `S = 16,384`,
`T = 512`, `W = 64`:

### Combined All-3-Circuits (`all`)

| Delta `D` | C11 Insns | C11 Cycles | Zed Insns | Zed Cycles | Zed IPC | Speedup |
| :--- | ---: | ---: | ---: | ---: | ---: | ---: |
| `D = 8` (`1x`) | `34,165,658` | `26,414,543` | `15,625,238` | `4,781,733` | `3.27` | **5.52x** |
| `D = 16` (`2x`) | `36,980,119` | `28,197,970` | `21,200,109` | `5,188,698` | `4.09` | **5.43x** |
| `D = 32` (`4x`) | `42,609,116` | `31,945,739` | `32,330,939` | `6,592,933` | `4.90` | **4.85x** |
| `D = 64` (`8x`) | `53,866,946` | `38,486,757` | `54,589,005` | `10,082,403` | `5.41` | **3.82x** |

**Exact `O(|delta|)` Marginal Instruction Scaling (Pure-Zed DBSP):**
- `D = 8 -> 16` (`+8` delta): `+5,574,871` insns (`696.9K` insns / delta unit)
- `D = 16 -> 32` (`+16` delta): `+11,130,830` insns (`695.7K` insns / delta unit — `2.00x`)
- `D = 32 -> 64` (`+32` delta): `+22,258,066` insns (`695.6K` insns / delta unit — `2.00x`)
- Fixed one-time `O(S)` initial-state seed overhead: `~10.05M` insns (`S = 16,384`).

### Per-Circuit Core-0 Hardware-PMU Breakdown (`D = 8` & `D = 64`)

| Circuit | `D` | C11 Insns | C11 Cycles | Zed Insns | Zed Cycles | Speedup |
| :--- | ---: | ---: | ---: | ---: | ---: | ---: |
| `w1_altneu_join` | `8` | `11,759,217` | `7,371,880` | `7,285,072` | `1,988,369` | **3.71x** |
| `w1_altneu_join` | `64` | `12,877,473` | `7,655,966` | `24,778,725` | `4,665,810` | **1.64x** |
| `w2_distinct` | `8` | `10,456,162` | `4,029,865` | `4,316,653` | `1,684,969` | **2.39x** |
| `w2_distinct` | `64` | `11,058,310` | `4,216,370` | `11,170,856` | `2,811,603` | **1.50x** |
| `w3_rolling_window` | `8` | `12,184,441` | `15,034,194` | `4,422,275` | `1,464,445` | **10.27x** |
| `w3_rolling_window` | `64` | `30,165,373` | `28,095,698` | `19,038,179` | `4,441,706` | **6.33x** |

## 3. Exact `incremental == batch` Parity (`ZED_RT_ASSERT_UNIQUE=1`, `0`-byte `diff -u`)

Every scale (`D = 8, 16, 32, 64`) produces bit-identical output between `dbsp_c` and
`ZED_RT_ASSERT_UNIQUE=1 dbsp_zed`, folding every tick's aggregate into a 32-bit FNV-1a digest:

- `D = 8`:
  - `w1_altneu_join s=16384 t=512 d=8 sum=1086 wsum=10523989 chk=c1bc2b80`
  - `w2_distinct s=16384 t=512 d=8 cnt=6484 ksum=53365802 chk=a2d3632e`
  - `w3_rolling_window s=16384 t=512 w=64 d=8 vsum=-224 act=253 chk=4717a78e`
- `D = 16`:
  - `w1_altneu_join s=16384 t=512 d=16 sum=2280 wsum=20250920 chk=e4a9659e`
  - `w2_distinct s=16384 t=512 d=16 cnt=6493 ksum=53271190 chk=2598d730`
  - `w3_rolling_window s=16384 t=512 w=64 d=16 vsum=259 act=490 chk=0fd1d9f9`
- `D = 32`:
  - `w1_altneu_join s=16384 t=512 d=32 sum=2637 wsum=22140196 chk=003d711e`
  - `w2_distinct s=16384 t=512 d=32 cnt=6511 ksum=53445452 chk=8b314582`
  - `w3_rolling_window s=16384 t=512 w=64 d=32 vsum=461 act=941 chk=04a0646e`
- `D = 64`:
  - `w1_altneu_join s=16384 t=512 d=64 sum=2360 wsum=20438811 chk=e94f9200`
  - `w2_distinct s=16384 t=512 d=64 cnt=6533 ksum=53615472 chk=71e01776`
  - `w3_rolling_window s=16384 t=512 w=64 d=64 vsum=-296 act=1736 chk=18061a60`

## 4. Compiler & Perceus Codegen Findings (`zedc inspect --emit clif`)

1. **Bounded Index Element Types Unlock Owned `pvec_set_owned` (`25.8x` Speedup on `w3`):** When the
   ring-key array `rk` was typed `[int]`, reading `ok = rk[slot]` produced a boxed `(tag, payload)`
   index even after narrowing via `is int[0..=16383]`, causing `aw.set(ok, w_after)` to emit a
   non-owned `pvec_set` (`u0:112`) with an extra `RC inc` that cloned the 16,384-element `aw` array
   on every eviction (`490.8M` insns at `D = 64`). Typing `rk: [int[0..=16383]]` unboxed `ok` to a
   raw `i64` and hit the `RC == 1` owned `FlatI64` fast path (`u0:47`), dropping `w3` to `19.0M`
   insns (**25.78x fewer instructions**, **27.26x fewer cycles**).
2. **Tail-Recursive Tick & Delta Loops (`tail_calls=1`):** Every inner delta loop (`w1_delta_tco`,
   `w2_delta_tco`, `w3_delta_fill_tco`, `w3_delta_slide_tco`) and outer tick loop compiles to a
   zero-overhead Cranelift self-loop with no hidden boxed loop counter.

## 5. Build & Verify

```sh
gcc -std=c11 -O3 -march=native -Wall -Wextra -Werror c/main.c -o dbsp_c
gcc -O2 -Wall -Wextra -Werror pmu_run.c -o pmu_run
zedc fmt --check zed/main.zed
zedc check --deny-warnings --dot-assign zed/main.zed
zedc build --strip --dot-assign -o dbsp_zed zed/main.zed
diff -u <(./dbsp_c 64 all) <(ZED_RT_ASSERT_UNIQUE=1 ./dbsp_zed 64 all)
taskset -c 0 ./pmu_run 5 ./dbsp_zed 16 all
```
