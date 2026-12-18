# ML Compiler-Pushdown Shootout (`benchmarks/ml_pushdown_shootout`)

Core-0 Hardware-PMU shootout comparing clean, declarative pure-Zed ML workloads
(DOCS/TODO §11.4–11.6) against idiomatic C11 (`gcc -O3 -march=native -std=c11 -lm`):

1. **W1 (§11.4 — `llama.cpp`-style Q4_K GEMV + Online Softmax)**: Packed GGUF Q4_K
   super-block (`QK_K = 256`, 8 sub-blocks of 32 weights, `(d, dmin)`, 6-bit
   `(sc, mn)`, 128 nibble bytes) fused dequant+dot GEMV streamed directly into
   single-pass Milakov-Gimelshein online safe softmax with zero logit arrays.
2. **W2 (§11.5 — PyTorch-style Fused MLP + Built-in `vjp`)**: Fused
   `matmul + bias + smooth-GELU + LayerNorm` forward pass + reverse-mode backward
   pass differentiating `gelu_bias_scalar` via ZedPL's built-in `vjp(...)` and
   accumulating gradients in `RC == 1` Perceus buffers.
3. **W3 (§11.6 — JAX-style `vmap(grad(f))` & ODE `scan`)**: Batched
   `vmap(grad(anharmonic_2d))` via ZedPL's built-in `grad(...)` across `N`
   particles (8 GD steps each, zero heap allocation) + `N`-step RK2 midpoint
   Duffing oscillator ODE `scan` with compile-time erased SI physical units
   (`with units(...)` / `without units(...)`).

## 1. Stripped AOT ELF Binary Sizes (`< 1 MB` Budget)

| Binary | Compiler / Flags | Size (bytes) | `< 1 MB` Gate |
| :--- | :--- | ---: | :--- |
| `ml_c` | `gcc -O3 -march=native -std=c11 -lm` | `24,856` | PASS |
| `ml_zed` | `zedc build --strip --dot-assign` | `554,880` | **PASS** |
| `neg_controls` | `zedc build --strip --dot-assign` | `243,640` | **PASS** |

## 2. Bit-Exact Parity (`ZED_RT_ASSERT_UNIQUE=1`, `live_objects() == 0`)

Both `--test` and `all` produce `0`-byte `diff -u` between `ml_c` and
`ZED_RT_ASSERT_UNIQUE=1 ml_zed`:

- `--test`:
  - `w1_q4k_gemv n=128 max=4.764659 out=-0.183564 chk=e36294a8c9a741`
  - `w2_fused_mlp_vjp n=64 loss=17.428303 gsum=-1.027416 chk=459f02930594ac`
  - `w3_vmap_grad_scan n=256 vg=0.164348 ode=3.124373 chk=72d81e3c9c990c`
- `all`:
  - `w1_q4k_gemv n=8192 max=4.873848 out=0.000739 chk=4869d85f5bf583`
  - `w2_fused_mlp_vjp n=4096 loss=17.273179 gsum=0.046444 chk=7894c7fe6bf56b`
  - `w3_vmap_grad_scan n=32768 vg=0.163994 ode=0.137444 chk=36695754b41c5c`

## 3. Core-0 Hardware-PMU Shootout: Pure Zed vs C11 `-O3 -march=native`

Measured via `ZED_BENCH_REQUIRE_PMU=1 pmu_run` pinned to Core 0
(`sched_setaffinity`, `perf_event_open` hardware `PERF_COUNT_HW_INSTRUCTIONS` &
`PERF_COUNT_HW_CPU_CYCLES`, `ZED_RT_ASSERT_UNIQUE=1` on Zed):

| Workload | C11 Insn | Zed Insn | Zed/C | C11 Cyc | Zed Cyc | Zed IPC | Zed RSS |
| :--- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `w1` (8192) | 14,717,442 | 391,658,978 | 26.61x | 4,894,118 | 76,745,566 | 5.10 | 10,084 KB |
| `w2` (4096) | 75,951,154 | 605,889,839 | 7.98x | 17,275,089 | 128,077,791 | 4.73 | 568 KB |
| `w3` (32768) | 8,605,310 | 157,088,474 | 18.25x | 7,411,298 | 49,634,361 | 3.16 | 524 KB |
| `all` | 98,998,686 | 1,061,997,171 | 10.73x | 28,717,195 | 238,878,013 | 4.45 | 10,216 KB |

### Pushdown Takeaways
- **Memory & Perceus `RC == 1` Reuse**: `w2` (`568 KB` RSS) and `w3` (`524 KB` RSS)
  sustain constant `O(1)` working-set memory across 4,096 tokens and 32,768
  particles/ODE steps under `ZED_RT_ASSERT_UNIQUE=1` (`live_objects() == 0`).
- **Compiler Pushdown Headroom**: The instruction gap vs `gcc -O3 -march=native`
  pinpoints high-leverage compiler-pushdown targets in `zedc`: packed byte-array
  construction/indexing in `w1` (`26.61x`), loop-interior built-in `vjp`/`grad`
  scalarization in `w2` (`7.98x`) and `w3` (`18.25x`), and SIMD vectorization of
  Q4_K nibble dot products.

## 4. Core-0 Hardware-PMU `1x -> 8x` Scaling & Fail-Closed Negative Controls

| Workload / Control | `1x` Insn | `8x` Insn | Insn Ratio | Cyc Ratio | Gate |
| :--- | ---: | ---: | ---: | ---: | :--- |
| `w1` (`1024 -> 8192`) | `49,260,700` | `391,659,704` | **`7.95x`** | `7.57x` | **PASS (`<= 9.0x`)** |
| `w2` (`512 -> 4096`) | `76,173,036` | `605,890,550` | **`7.95x`** | `7.72x` | **PASS (`<= 9.0x`)** |
| `w3` (`4096 -> 32768`) | `19,867,205` | `157,089,302` | **`7.91x`** | `7.33x` | **PASS (`<= 9.0x`)** |
| neg quad (64 -> 512) | 16,660,465 | 1,052,795,463 | **63.19x** | 56.25x | **FAIL-CLOSED (> 10.5x)** |
| `neg alloc` (`32 -> 256`) | `472,262` | `2,462,575` | **`5.21x`** | `1.73x` | **FAIL-CLOSED (`> 1.5x`)** |
