#!/usr/bin/env python3
"""Reproducible 1..16-core hardware-PMU scalability runner for Zed benchmarks.

Supports core benchmarks (including ``levenshtein_dp``), HTTP Arena, and the ML
suite (``ml_llama_q4_gemv``, ``ml_torch_autograd``, ``ml_jax_vmap_scan``). Pins
threads via ``taskset``, collects Linux ``perf stat`` hardware PMU counters
(``instructions``, ``cycles``, ``cache-misses``), wall-clock median/IQR ms, and
peak RSS, enforces bit-identical stdout SHA-256 parity across all core counts
(``1-core == N-core``), writes ``results/multicore_scaling.{json,csv}``, and
automatically regenerates Seaborn scalability charts.
"""

from __future__ import annotations

import argparse
import csv
import hashlib
import json
import math
import os
import platform
import resource
import shutil
import statistics
import subprocess
import sys
import tempfile
import time
from datetime import datetime, timezone
from pathlib import Path
from typing import Any

ROOT = Path(__file__).resolve().parent.parent
MANIFEST_PATH = ROOT / "manifest.json"
DEFAULT_OUT_JSON = ROOT / "results" / "multicore_scaling.json"
DEFAULT_OUT_CSV = ROOT / "results" / "multicore_scaling.csv"
PMU_EVENTS = ["instructions", "cycles", "cache-misses"]

CORE_BENCHMARKS = [
    "nbody",
    "spectral_norm",
    "binary_trees",
    "mandelbrot",
    "fannkuch_redux",
    "word_freq_hash",
    "json_escape_scan",
    "graph_dijkstra",
    "levenshtein_dp",
    "levenshtein_rec",
    "loops_u",
]
BDDICKEN_BENCHMARKS = [
    "bddicken_hello_world",
    "bddicken_fibonacci",
    "bddicken_loops",
    "bddicken_levenshtein",
]
ML_BENCHMARKS = [
    "ml_llama_q4_gemv",
    "ml_torch_autograd",
    "ml_jax_vmap_scan",
]


def parse_core_counts(cores_arg: str, all_cores: bool) -> list[int]:
    if all_cores:
        return list(range(1, 17))
    counts: list[int] = []
    for tok in cores_arg.split(","):
        tok = tok.strip()
        if not tok:
            continue
        val = int(tok)
        if val < 1:
            raise ValueError(f"core count must be >= 1, got {val}")
        if val not in counts:
            counts.append(val)
    if not counts:
        raise ValueError("at least one core count is required")
    if 1 not in counts:
        counts.insert(0, 1)
    return sorted(counts)


def available_cpus() -> list[int]:
    try:
        raw = sorted(os.sched_getaffinity(0))
    except AttributeError:
        raw = list(range(os.cpu_count() or 1))
    # Prefer one logical CPU per physical core first (SMT-free) before adding siblings.
    primary: list[int] = []
    siblings: list[int] = []
    seen_groups: set[str] = set()
    for c in raw:
        sib_path = Path(f"/sys/devices/system/cpu/cpu{c}/topology/thread_siblings_list")
        if sib_path.is_file():
            grp = sib_path.read_text(encoding="utf-8", errors="replace").strip()
            if grp not in seen_groups:
                seen_groups.add(grp)
                primary.append(c)
            else:
                siblings.append(c)
        else:
            primary.append(c)
    return primary + siblings


def cpu_set_for(cores: int, cpus: list[int]) -> str:
    chosen = cpus[: min(cores, len(cpus))]
    return ",".join(str(c) for c in chosen)


def probe_perf_available() -> tuple[bool, str | None]:
    perf = shutil.which("perf")
    if not perf:
        return False, "perf binary not found on PATH"
    res = subprocess.run(
        [perf, "stat", "-x", ",", "-e", "instructions", "--", "true"],
        capture_output=True,
        text=True,
    )
    if res.returncode != 0:
        msg = (res.stderr or res.stdout).strip().splitlines()
        return False, msg[-1] if msg else f"perf exited with status {res.returncode}"
    for line in res.stderr.splitlines():
        parts = line.split(",")
        if len(parts) >= 3 and "instructions" in parts[2]:
            val = parts[0].strip()
            if val.isdigit():
                return True, None
            return False, f"perf counter unavailable ({val})"
    return False, "perf did not report instructions counter"


def parse_perf_csv(stderr_text: str) -> dict[str, int]:
    out: dict[str, int] = {}
    for line in stderr_text.splitlines():
        parts = [p.strip() for p in line.split(",")]
        if len(parts) < 3:
            continue
        raw_val, ev_name = parts[0], parts[2]
        for target in PMU_EVENTS:
            if ev_name == target or ev_name.startswith(f"{target}:"):
                if raw_val.isdigit():
                    out[target] = int(raw_val)
    return out


def find_zed_source(bench: str) -> Path | None:
    bdir = ROOT / "benchmarks" / bench / "zed"
    for cand in ("main_par.zed", "main.zed"):
        p = bdir / cand
        if p.is_file():
            return p
    return None


def build_zed_binary(bench: str, zedc: str) -> Path:
    src = find_zed_source(bench)
    if src is None:
        raise FileNotFoundError(f"no Zed source found for benchmark '{bench}'")
    out_dir = ROOT / "build" / bench
    out_dir.mkdir(parents=True, exist_ok=True)
    bin_path = out_dir / "zed_multicore"
    cmd = [zedc, "build", "--dot-assign", "--strip", "--no-dwarf", "--opt", "speed", str(src), "-o", str(bin_path)]
    res = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True)
    if res.returncode != 0:
        raise RuntimeError(f"failed to build {bench}: {res.stderr.strip()}")
    return bin_path


def run_single_timed(cmd: list[str], env: dict[str, str]) -> tuple[float, bytes, int]:
    if hasattr(os, "wait4"):
        with tempfile.TemporaryFile() as out_f, tempfile.TemporaryFile() as err_f:
            t0 = time.perf_counter_ns()
            proc = subprocess.Popen(cmd, env=env, stdout=out_f, stderr=err_f)
            _, status, ru = os.wait4(proc.pid, 0)
            dt_ms = (time.perf_counter_ns() - t0) / 1e6
            rc = os.waitstatus_to_exitcode(status)
            out_f.seek(0)
            stdout = out_f.read()
            if rc != 0:
                err_f.seek(0)
                raise RuntimeError(
                    f"command {' '.join(cmd)} failed (rc={rc}): "
                    f"{err_f.read().decode(errors='replace').strip()}"
                )
            rss = int(ru.ru_maxrss)
            rss_kib = (rss // 1024) if sys.platform == "darwin" else rss
            return dt_ms, stdout, rss_kib
    t0 = time.perf_counter_ns()
    proc = subprocess.run(cmd, env=env, capture_output=True)
    dt_ms = (time.perf_counter_ns() - t0) / 1e6
    if proc.returncode != 0:
        raise RuntimeError(
            f"command {' '.join(cmd)} failed (rc={proc.returncode}): "
            f"{proc.stderr.decode(errors='replace').strip()}"
        )
    return dt_ms, proc.stdout, 0


def measure_point(
    bin_path: Path,
    arg_n: str,
    cores: int,
    cpus: list[int],
    samples: int,
    warmup: int,
    use_pmu: bool,
) -> dict[str, Any]:
    cpu_list = cpu_set_for(cores, cpus)
    env = os.environ.copy()
    env["ZED_THREADS"] = str(cores)
    env["ZED_RT_WORKERS"] = str(cores)

    base_cmd: list[str] = []
    if shutil.which("taskset"):
        base_cmd.extend(["taskset", "-c", cpu_list])
    base_cmd.extend([str(bin_path), arg_n])

    for _ in range(warmup):
        run_single_timed(base_cmd, env)

    times_ms: list[float] = []
    stdout_bytes = b""
    peak_rss = 0
    for _ in range(samples):
        dt_ms, out, rss = run_single_timed(base_cmd, env)
        times_ms.append(round(dt_ms, 3))
        stdout_bytes = out
        peak_rss = max(peak_rss, rss)

    sha = hashlib.sha256(stdout_bytes).hexdigest()
    med = round(statistics.median(times_ms), 3)
    q = statistics.quantiles(times_ms, n=4) if len(times_ms) >= 4 else [med, med, med]
    iqr = round(q[2] - q[0], 3)

    pmu: dict[str, int] | None = None
    pmu_err: str | None = None
    if use_pmu:
        perf_cmd = ["perf", "stat", "-x", ",", "-e", ",".join(PMU_EVENTS), "--", *base_cmd]
        pres = subprocess.run(perf_cmd, env=env, capture_output=True, text=True)
        if pres.returncode == 0:
            parsed = parse_perf_csv(pres.stderr)
            if "instructions" in parsed:
                pmu = parsed
            else:
                pmu_err = "perf stat returned no instructions counter"
        else:
            pmu_err = pres.stderr.strip().splitlines()[-1] if pres.stderr.strip() else "perf failed"

    ipc = None
    if pmu and pmu.get("cycles", 0) > 0 and "instructions" in pmu:
        ipc = round(pmu["instructions"] / pmu["cycles"], 3)

    rel_bin = str(bin_path.relative_to(ROOT)) if bin_path.is_relative_to(ROOT) else bin_path.name
    display_cmd = [rel_bin if tok == str(bin_path) else tok for tok in base_cmd]
    return {
        "cores": cores,
        "cpus": cpu_list,
        "command": ["env", f"ZED_THREADS={cores}", f"ZED_RT_WORKERS={cores}", *display_cmd],
        "wall": {
            "median_ms": med,
            "iqr_ms": iqr,
            "min_ms": min(times_ms),
            "max_ms": max(times_ms),
            "samples_ms": times_ms,
        },
        "peak_rss_kib": peak_rss,
        "pmu": pmu,
        "pmu_error": pmu_err,
        "stdout_sha256": sha,
        "ipc": ipc,
    }


def write_csv(data: dict[str, Any], csv_path: Path) -> None:
    csv_path.parent.mkdir(parents=True, exist_ok=True)
    fields = [
        "benchmark",
        "cores",
        "median_ms",
        "iqr_ms",
        "speedup",
        "efficiency",
        "instructions",
        "cycles",
        "cache_misses",
        "ipc",
        "insn_inflation",
        "peak_rss_kib",
        "parity_ok",
    ]
    with csv_path.open("w", newline="", encoding="utf-8") as fh:
        writer = csv.DictWriter(fh, fieldnames=fields)
        writer.writeheader()
        for bname, binfo in data.get("results", {}).items():
            for pt in binfo.get("points", []):
                pmu = pt.get("pmu") or {}
                writer.writerow(
                    {
                        "benchmark": bname,
                        "cores": pt["cores"],
                        "median_ms": pt["wall"]["median_ms"],
                        "iqr_ms": pt["wall"]["iqr_ms"],
                        "speedup": pt.get("speedup", ""),
                        "efficiency": pt.get("efficiency", ""),
                        "instructions": pmu.get("instructions", ""),
                        "cycles": pmu.get("cycles", ""),
                        "cache_misses": pmu.get("cache-misses", ""),
                        "ipc": pt.get("ipc", ""),
                        "insn_inflation": pt.get("insn_inflation", ""),
                        "peak_rss_kib": pt.get("peak_rss_kib", ""),
                        "parity_ok": pt.get("sha_matches_1core", True),
                    }
                )


def invoke_multicore_charts(json_path: Path, charts_dir: Path) -> bool:
    script = ROOT / "scripts" / "plot_multicore_charts.py"
    if not script.is_file():
        return False
    uv_bin = shutil.which("uv")
    if uv_bin:
        cmd = [
            uv_bin,
            "run",
            "--with",
            "matplotlib",
            "--with",
            "seaborn",
            "python3",
            "-W",
            "error",
            str(script),
            "--input",
            str(json_path),
            "--out-dir",
            str(charts_dir),
        ]
    else:
        cmd = [sys.executable, "-W", "error", str(script), "--input", str(json_path), "--out-dir", str(charts_dir)]
    env = os.environ.copy()
    env.setdefault("MPLBACKEND", "Agg")
    res = subprocess.run(cmd, cwd=ROOT, env=env)
    return res.returncode == 0


def select_benchmarks(benches_arg: str | None, suite: str) -> list[str]:
    if benches_arg:
        return [b.strip() for b in benches_arg.split(",") if b.strip()]
    if suite == "core":
        return list(CORE_BENCHMARKS)
    if suite == "bddicken":
        return list(BDDICKEN_BENCHMARKS)
    if suite == "ml":
        return list(ML_BENCHMARKS)
    return [*CORE_BENCHMARKS, *BDDICKEN_BENCHMARKS, *ML_BENCHMARKS]


def resolve_default_zedc() -> str:
    env_z = os.environ.get("ZEDC", "").strip()
    if env_z:
        return env_z
    found = shutil.which("zedc")
    if found:
        return found
    for rel in ("build/cargo/release/zedc", "target/release/zedc"):
        sibling = ROOT.parent / "zedc" / rel
        if sibling.is_file():
            return str(sibling)
    return "zedc"


def main() -> int:
    parser = argparse.ArgumentParser(description="Run 1..16-core hardware-PMU scalability suite.")
    parser.add_argument("--cores", default="1,2,4,8,12,16", help="Comma-separated core counts (default: 1,2,4,8,12,16)")
    parser.add_argument("--all-cores", action="store_true", help="Benchmark every core count 1..=16")
    parser.add_argument("--suite", choices=["core", "bddicken", "ml", "all"], default="all")
    parser.add_argument("--benches", default=None, help="Explicit comma-separated benchmark names")
    parser.add_argument("--mode", choices=["smoke", "bench"], default="bench")
    parser.add_argument("--samples", type=int, default=5)
    parser.add_argument("--warmup", type=int, default=1)
    parser.add_argument("--zedc", default=resolve_default_zedc())
    parser.add_argument("--require-pmu", action="store_true", help="Fail closed if perf PMU is unavailable")
    parser.add_argument("--allow-wall-fallback", action="store_true", help="Continue with wall clock when PMU is blocked")
    parser.add_argument("--out-json", type=Path, default=DEFAULT_OUT_JSON)
    parser.add_argument("--out-csv", type=Path, default=DEFAULT_OUT_CSV)
    parser.add_argument("--charts-dir", type=Path, default=ROOT / "charts")
    parser.add_argument("--no-charts", action="store_true", help="Skip automatic Seaborn chart generation")
    args = parser.parse_args()

    core_counts = parse_core_counts(args.cores, args.all_cores)
    env_require_pmu = os.environ.get("ZED_BENCH_REQUIRE_PMU", "").strip().lower() in ("1", "true", "yes")
    require_pmu = args.require_pmu or env_require_pmu
    pmu_ok, pmu_reason = probe_perf_available()
    if not pmu_ok:
        if require_pmu or not args.allow_wall_fallback:
            print(
                f"error: Linux perf hardware PMU unavailable ({pmu_reason}). "
                "Pass --allow-wall-fallback for sandbox/CI smoke runs.",
                file=sys.stderr,
            )
            return 2
        print(f"note: PMU unavailable ({pmu_reason}); running with --allow-wall-fallback", file=sys.stderr)

    if shutil.which(args.zedc) is None and not Path(args.zedc).is_file():
        print(
            f"error: zedc compiler not found at '{args.zedc}'. Pass --zedc /path/to/zedc or add zedc to PATH.",
            file=sys.stderr,
        )
        return 2

    manifest = json.loads(MANIFEST_PATH.read_text(encoding="utf-8"))
    benches_meta = manifest.get("benchmarks", {})
    selected = select_benchmarks(args.benches, args.suite)
    cpus = available_cpus()

    results: dict[str, Any] = {}
    all_parity_ok = True
    for bname in selected:
        meta = benches_meta.get(bname)
        if not meta:
            print(f"warn: benchmark '{bname}' not in manifest.json; skipping", file=sys.stderr)
            continue
        arg_n = str(meta.get("smoke_n" if args.mode == "smoke" else "bench_n", "1"))
        bin_path = build_zed_binary(bname, args.zedc)
        points: list[dict[str, Any]] = []
        base_ms: float | None = None
        base_insns: int | None = None
        sha_1core: str | None = None
        bench_parity = True

        expected_sha = meta.get("smoke_sha256" if args.mode == "smoke" else "bench_sha256")
        for idx, c in enumerate(core_counts):
            pt = measure_point(bin_path, arg_n, c, cpus, args.samples, args.warmup, pmu_ok)
            if c == 1 or (idx == 0 and base_ms is None):
                base_ms = pt["wall"]["median_ms"]
                base_insns = (pt["pmu"] or {}).get("instructions")
                sha_1core = pt["stdout_sha256"]
            matches_1core = pt["stdout_sha256"] == sha_1core
            if expected_sha and pt["stdout_sha256"] != expected_sha:
                matches_1core = False
            bench_parity = bench_parity and matches_1core
            speedup = round(base_ms / pt["wall"]["median_ms"], 3) if base_ms and pt["wall"]["median_ms"] > 0 else 1.0
            eff = round(speedup / c, 4)
            insns = (pt["pmu"] or {}).get("instructions")
            infl = round(insns / base_insns, 4) if base_insns and insns else None
            pt["sha_matches_1core"] = matches_1core
            pt["speedup"] = speedup
            pt["efficiency"] = eff
            pt["insn_inflation"] = infl
            points.append(pt)

        all_parity_ok = all_parity_ok and bench_parity
        results[bname] = {
            "domain": meta.get("domain", ""),
            "n": arg_n,
            "sha256_1core": sha_1core,
            "parity_ok": bench_parity,
            "points": points,
        }

    geomean_speedup: dict[str, float] = {}
    for c in core_counts:
        vals = [
            pt["speedup"]
            for binfo in results.values()
            for pt in binfo["points"]
            if pt["cores"] == c and pt["speedup"] > 0
        ]
        if vals:
            geomean_speedup[str(c)] = round(math.exp(sum(math.log(v) for v in vals) / len(vals)), 3)

    payload = {
        "schema_version": 1,
        "kind": "multicore_scaling",
        "timestamp_utc": datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "mode": args.mode,
        "pmu_enabled": pmu_ok,
        "pmu_events": PMU_EVENTS if pmu_ok else [],
        "core_counts": core_counts,
        "host": {
            "machine": platform.machine(),
            "system": platform.system(),
            "logical_cpus": len(cpus),
        },
        "results": results,
        "geomean_speedup": geomean_speedup,
        "all_parity_ok": all_parity_ok,
    }
    args.out_json.parent.mkdir(parents=True, exist_ok=True)
    args.out_json.write_text(json.dumps(payload, indent=2) + "\n", encoding="utf-8")
    write_csv(payload, args.out_csv)
    print(f"wrote {args.out_json} and {args.out_csv} (parity_ok={all_parity_ok})")

    charts_ok = True
    if not args.no_charts:
        charts_ok = invoke_multicore_charts(args.out_json, args.charts_dir)

    return 0 if (all_parity_ok and charts_ok) else 1


if __name__ == "__main__":
    raise SystemExit(main())
