# `event_loop_pipeline`

Deterministic multi-source priority event loop with bounded ring-buffer queues, high/low water-mark backpressure pausing/resuming, and two communicating stage loops connected by a typed bounded channel.

## Workload

- **Multi-source ingress**: Draws `N` chronologically ordered events (`default N = 65536`) from a 31-bit LCG (`seed = 777`) into three priority ring buffers (`PRIO_HI = 0`, `PRIO_MID = 1`, `PRIO_LO = 2`, capacity `64` each) in bursts of `2` per tick while not paused.
- **Stage 1 -> Bounded Channel**: Drains up to `2` events per tick in strict priority order into a typed bounded channel (`CHAN_CAP = 32`). Reaching `CHAN_HI_WM = 24` triggers backpressure pause; draining to `CHAN_LO_WM = 8` resumes ingress.
- **Stage 2 Consumer**: Drains `1` message per tick normally (`2` when paused) and folds a 56-bit rolling checksum `chk`.
- **Output**: Single canonical line:
  `events=<N> processed=<processed> dropped=<dropped> pauses=<pauses> resumes=<resumes> chk=<14-hex>`

## Implementations

- `zed/main.zed`: Pure Zed (`PortCaps = []` on all compute helpers, stdout-only `main`) using fixed-capacity ring buffers updated via Perceus `RC == 1` in-place array updates.
- `c/main.c`: Clean, idiomatic modular C11 baseline compiled with `gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -lm`.

## Usage

```bash
gcc -O3 -march=native -flto -ffp-contract=off -std=c11 c/main.c -lm -o event_loop_pipeline_c
./event_loop_pipeline_c 65536

zedc build --opt release zed/main.zed -o event_loop_pipeline_zed
./event_loop_pipeline_zed 65536
```
