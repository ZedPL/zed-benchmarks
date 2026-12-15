#!/usr/bin/env python3
"""Pure-Zed ML Benchmark Runner: Zed AOT vs GCC -O3 C + 1..N-core scaling.

Compiles, verifies, and benchmarks all three lightweight pure-Zed ML workloads:
  1. ``benchmarks/ml_llama_q4_gemv``   — Q4_0 x Q8_0 GEMV + RMSNorm + RoPE + KV-cache + SwiGLU
  2. ``benchmarks/ml_torch_autograd``  — 2-layer MLP forward + analytic reverse-mode VJP + AdamW
  3. ``benchmarks/ml_jax_vmap_scan``   — batched vmap(grad(f)) + SSM lax.scan + SI-units kinematics

Enforces:
  - ``zedc fmt --check`` and ``zedc check --dot-assign --deny-warnings`` on every ML ``.zed`` file
  - Stripped standalone AOT ELF size ``< 1 MB`` (1,048,576 bytes) and ``0`` leaked compiler symbols
  - Bit-identical stdout & FNV-1a checksum parity between Zed AOT and GCC ``-O3 -march=native`` C
  - 1..N-core scaling sweep (``ZED_THREADS`` / ``ZED_RT_WORKERS`` / ``OMP_NUM_THREADS`` + ``taskset``)
  - Structured JSON output in ``results/ml_benchmarks.json`` (zero host user paths)
"""

from __future__ import annotations

import argparse
import hashlib
import json
import math
import os
import platform
import re
import shutil
import statistics
import subprocess
import time
from datetime import datetime, timezone
from pathlib import Path
from typing import Any

ROOT = Path(__file__).resolve().parent.parent
BUILD_DIR = ROOT / "build" / "ml"
DEFAULT_OUT = ROOT / "results" / "ml_benchmarks.json"

ML_BENCHMARKS: list[dict[str, Any]] = [
    {
        "id": "ml_llama_q4_gemv",
        "label": "Llama Q4_0 GEMV\n+ RoPE + SwiGLU",
        "short_label": "Llama Q4 GEMV",
        "domain": "ml-quantized-llm",
        "smoke_n": 20,
        "bench_n": 120,
    },
    {
        "id": "ml_torch_autograd",
        "label": "PyTorch MLP VJP\n+ AdamW",
        "short_label": "Torch Autograd",
        "domain": "ml-autograd-adamw",
        "smoke_n": 20,
        "bench_n": 120,
    },
    {
        "id": "ml_jax_vmap_scan",
        "label": "JAX vmap(grad)\n+ SSM/Units Scan",
        "short_label": "JAX vmap+scan",
        "domain": "ml-vmap-scan-units",
        "smoke_n": 50,
        "bench_n": 500,
    },
]

MAX_BINARY_BYTES = 1_048_576  # 1 MB hard ceiling
FORBIDDEN_SYMBOL_RE = re.compile(
    r"(zed_check|zed_opt|zed_stage|zed_driver|zed_syntax|zed_types|zed_resolve|cranelift)", re.IGNORECASE
)
CHK_RE = re.compile(r"\bchk=([0-9a-fA-F]{16})\b")


def resolve_zedc(cli_zedc: str | None) -> str:
    if cli_zedc:
        return cli_zedc
    env_zedc = os.environ.get("ZEDC")
    if env_zedc:
        return env_zedc
    sibling = ROOT.parent / "zedc" / "build" / "cargo" / "release" / "zedc"
    if sibling.is_file():
        return str(sibling)
    found = shutil.which("zedc")
    if found:
        return found
    raise FileNotFoundError("Could not locate `zedc` binary; pass --zedc or set ZEDC env var.")


def tool_version(cmd: list[str]) -> str:
    try:
        res = subprocess.run(cmd, capture_output=True, text=True, check=False)
        out = (res.stdout or res.stderr).strip().splitlines()
        return out[0].strip() if out else "unknown"
    except OSError:
        return "unavailable"


def cpu_model_name() -> str:
    cpuinfo = Path("/proc/cpuinfo")
    if cpuinfo.is_file():
        for line in cpuinfo.read_text(encoding="utf-8", errors="replace").splitlines():
            if line.lower().startswith("model name"):
                _, _, val = line.partition(":")
                return val.strip()
    return platform.processor() or platform.machine()


def parse_thread_list(raw: str | None, max_cpus: int) -> list[int]:
    if raw:
        vals = sorted({int(tok.strip()) for tok in raw.split(",") if tok.strip()})
        return [k for k in vals if 1 <= k <= max(1, max_cpus)]
    candidates = [1, 2, 4, 8, 16]
    chosen = [k for k in candidates if k <= max_cpus]
    if max_cpus not in chosen and max_cpus >= 1:
        chosen.append(max_cpus)
    return sorted(set(chosen))


def check_zed_sources(zedc: str) -> None:
    for spec in ML_BENCHMARKS:
        src = ROOT / "benchmarks" / spec["id"] / "zed" / "main.zed"
        fmt_res = subprocess.run(
            [zedc, "fmt", "--check", str(src)], capture_output=True, text=True, check=False
        )
        if fmt_res.returncode != 0:
            raise RuntimeError(f"zedc fmt --check failed for {src}:\n{fmt_res.stderr}{fmt_res.stdout}")
        chk_res = subprocess.run(
            [zedc, "check", "--dot-assign", "--deny-warnings", str(src)],
            capture_output=True,
            text=True,
            check=False,
        )
        if chk_res.returncode != 0:
            raise RuntimeError(
                f"zedc check --dot-assign --deny-warnings failed for {src}:\n"
                f"{chk_res.stderr}{chk_res.stdout}"
            )


def count_leaked_compiler_symbols(binary: Path) -> int:
    leaks = 0
    readelf = shutil.which("readelf")
    if readelf:
        res = subprocess.run([readelf, "-sW", str(binary)], capture_output=True, text=True, check=False)
        for line in res.stdout.splitlines():
            if FORBIDDEN_SYMBOL_RE.search(line):
                leaks += 1
    strings_bin = shutil.which("strings")
    if strings_bin:
        res = subprocess.run([strings_bin, str(binary)], capture_output=True, text=True, check=False)
        for line in res.stdout.splitlines():
            if FORBIDDEN_SYMBOL_RE.search(line):
                leaks += 1
    return leaks


def build_benchmarks(zedc: str) -> dict[str, dict[str, Any]]:
    BUILD_DIR.mkdir(parents=True, exist_ok=True)
    strip_bin = shutil.which("strip")
    artifacts: dict[str, dict[str, Any]] = {}
    for spec in ML_BENCHMARKS:
        bid = spec["id"]
        bdir = BUILD_DIR / bid
        bdir.mkdir(parents=True, exist_ok=True)
        zed_src = ROOT / "benchmarks" / bid / "zed" / "main.zed"
        c_src = ROOT / "benchmarks" / bid / "c" / "main.c"
        zed_bin = bdir / "zed"
        c_bin = bdir / "c"

        zed_cmd = [
            zedc,
            "build",
            "--dot-assign",
            "--strip",
            "--no-dwarf",
            "--opt",
            "speed",
            "-o",
            str(zed_bin),
            str(zed_src),
        ]
        zres = subprocess.run(zed_cmd, capture_output=True, text=True, check=False)
        if zres.returncode != 0:
            raise RuntimeError(f"Zed build failed for {bid}:\n{zres.stderr}{zres.stdout}")

        c_cmd = [
            "gcc",
            "-O3",
            "-march=native",
            "-flto",
            "-ffp-contract=off",
            "-std=c11",
            str(c_src),
            "-o",
            str(c_bin),
            "-lm",
        ]
        cres = subprocess.run(c_cmd, capture_output=True, text=True, check=False)
        if cres.returncode != 0:
            raise RuntimeError(f"GCC build failed for {bid}:\n{cres.stderr}{cres.stdout}")
        if strip_bin:
            subprocess.run([strip_bin, str(c_bin)], capture_output=True, check=False)

        zed_bytes = zed_bin.stat().st_size
        c_bytes = c_bin.stat().st_size
        leaked = count_leaked_compiler_symbols(zed_bin)
        if zed_bytes >= MAX_BINARY_BYTES:
            raise RuntimeError(
                f"{bid} stripped Zed AOT ELF exceeds 1 MB limit: {zed_bytes} bytes"
            )
        if leaked != 0:
            raise RuntimeError(f"{bid} Zed AOT ELF leaked {leaked} compiler symbols/strings")

        artifacts[bid] = {
            "zed_bin": zed_bin,
            "c_bin": c_bin,
            "zed_binary_bytes": zed_bytes,
            "c_binary_bytes": c_bytes,
            "zed_leaked_symbols": leaked,
        }
    return artifacts


def run_timed(
    binary: Path,
    n_arg: int,
    threads: int,
    warmup: int,
    samples: int,
    use_taskset: bool,
) -> dict[str, Any]:
    env = os.environ.copy()
    env["ZED_THREADS"] = str(threads)
    env["ZED_RT_WORKERS"] = str(threads)
    env["OMP_NUM_THREADS"] = str(threads)

    base_cmd = [str(binary), str(n_arg)]
    if use_taskset and shutil.which("taskset"):
        try:
            avail = sorted(os.sched_getaffinity(0))
        except AttributeError:
            avail = list(range(os.cpu_count() or 1))
        primary: list[int] = []
        siblings: list[int] = []
        seen_grp: set[str] = set()
        for c in avail:
            sib = Path(f"/sys/devices/system/cpu/cpu{c}/topology/thread_siblings_list")
            if sib.is_file():
                grp = sib.read_text(encoding="utf-8", errors="replace").strip()
                if grp not in seen_grp:
                    seen_grp.add(grp)
                    primary.append(c)
                else:
                    siblings.append(c)
            else:
                primary.append(c)
        ordered = primary + siblings
        chosen = ordered[: min(threads, len(ordered))]
        cpu_set = ",".join(str(c) for c in chosen) if chosen else "0"
        cmd = ["taskset", "-c", cpu_set] + base_cmd
    else:
        cmd = base_cmd

    last_stdout = ""
    for _ in range(warmup):
        res = subprocess.run(cmd, env=env, capture_output=True, text=True, check=False)
        if res.returncode != 0:
            raise RuntimeError(f"Warmup failed for {cmd}: {res.stderr}")
        last_stdout = res.stdout

    times_ms: list[float] = []
    for _ in range(samples):
        t0 = time.perf_counter()
        res = subprocess.run(cmd, env=env, capture_output=True, text=True, check=False)
        elapsed_ms = (time.perf_counter() - t0) * 1000.0
        if res.returncode != 0:
            raise RuntimeError(f"Run failed for {cmd}: {res.stderr}")
        if last_stdout and res.stdout != last_stdout:
            raise RuntimeError(
                f"Non-deterministic stdout for {binary} (threads={threads}):\n"
                f"  prev={last_stdout!r}\n  curr={res.stdout!r}"
            )
        last_stdout = res.stdout
        times_ms.append(elapsed_ms)

    times_sorted = sorted(times_ms)
    p95_idx = min(len(times_sorted) - 1, max(0, int(math.ceil(0.95 * len(times_sorted))) - 1))
    chk_m = CHK_RE.search(last_stdout)
    return {
        "samples_ms": [round(t, 4) for t in times_ms],
        "median_ms": round(statistics.median(times_ms), 4),
        "mean_ms": round(statistics.mean(times_ms), 4),
        "min_ms": round(times_sorted[0], 4),
        "p95_ms": round(times_sorted[p95_idx], 4),
        "stdout": last_stdout,
        "sha256": hashlib.sha256(last_stdout.encode("utf-8")).hexdigest(),
        "checksum": chk_m.group(1) if chk_m else "",
    }


def main() -> int:
    parser = argparse.ArgumentParser(description="Run pure-Zed vs GCC -O3 C ML benchmarks.")
    parser.add_argument("--mode", choices=["smoke", "bench"], default="bench")
    parser.add_argument("--size", type=int, default=None, help="Override N for all ML benchmarks")
    parser.add_argument("--samples", type=int, default=5, help="Measured samples per target")
    parser.add_argument("--warmup", type=int, default=1, help="Warmup runs per target")
    parser.add_argument("--threads", type=str, default=None, help="Comma-separated thread counts (e.g. 1,2)")
    parser.add_argument("--zedc", type=str, default=None, help="Path to zedc binary")
    parser.add_argument("--skip-checks", action="store_true", help="Skip zedc fmt/check preflight")
    parser.add_argument("--out", type=Path, default=DEFAULT_OUT, help="Output JSON path")
    parser.add_argument("--charts-dir", type=Path, default=ROOT / "docs" / "charts", help="Output Seaborn charts dir")
    parser.add_argument("--no-charts", action="store_true", help="Skip Seaborn ML chart regeneration")
    args = parser.parse_args()

    zedc = resolve_zedc(args.zedc)
    max_cpus = os.cpu_count() or 1
    thread_counts = parse_thread_list(args.threads, max_cpus)

    if not args.skip_checks:
        print("Running zedc fmt --check and zedc check --dot-assign --deny-warnings ...")
        check_zed_sources(zedc)

    print("Building stripped Zed AOT & GCC -O3 -march=native C binaries ...")
    artifacts = build_benchmarks(zedc)

    results_list: list[dict[str, Any]] = []
    ratios: list[float] = []

    for spec in ML_BENCHMARKS:
        bid = spec["id"]
        n_arg = args.size if args.size is not None else spec[f"{args.mode}_n"]
        art = artifacts[bid]

        print(f"\n=== {bid} (N={n_arg}) ===")
        c_1t = run_timed(art["c_bin"], n_arg, 1, args.warmup, args.samples, use_taskset=True)
        zed_1t = run_timed(art["zed_bin"], n_arg, 1, args.warmup, args.samples, use_taskset=True)

        parity_ok = (zed_1t["stdout"] == c_1t["stdout"]) and (zed_1t["checksum"] == c_1t["checksum"])
        if not parity_ok:
            raise RuntimeError(
                f"Checksum/stdout mismatch for {bid}!\n"
                f"  Zed: {zed_1t['stdout']!r}\n"
                f"  C  : {c_1t['stdout']!r}"
            )
        manifest_path = ROOT / "manifest.json"
        if args.size is None and manifest_path.is_file():
            mdata = json.loads(manifest_path.read_text(encoding="utf-8"))
            mb = mdata.get("benchmarks", {}).get(bid, {})
            exp_sha = mb.get("smoke_sha256" if args.mode == "smoke" else "bench_sha256")
            if exp_sha and zed_1t["sha256"] != exp_sha:
                raise RuntimeError(
                    f"Manifest SHA-256 mismatch for {bid} ({args.mode}): "
                    f"got {zed_1t['sha256']}, expected {exp_sha}"
                )

        ratio_zed_over_c = zed_1t["median_ms"] / c_1t["median_ms"] if c_1t["median_ms"] > 0 else 0.0
        speedup_vs_c = c_1t["median_ms"] / zed_1t["median_ms"] if zed_1t["median_ms"] > 0 else 0.0
        ratios.append(ratio_zed_over_c)

        scaling_rows: list[dict[str, Any]] = []
        base_ms = zed_1t["median_ms"]
        for k in thread_counts:
            z_k = zed_1t if k == 1 else run_timed(
                art["zed_bin"], n_arg, k, args.warmup, args.samples, use_taskset=True
            )
            if z_k["stdout"] != zed_1t["stdout"]:
                raise RuntimeError(f"1-core != {k}-core determinism violation in {bid}")
            sp = base_ms / z_k["median_ms"] if z_k["median_ms"] > 0 else 1.0
            eff = (sp / k) * 100.0
            scaling_rows.append(
                {
                    "threads": k,
                    "median_ms": z_k["median_ms"],
                    "min_ms": z_k["min_ms"],
                    "speedup": round(sp, 4),
                    "efficiency_pct": round(eff, 2),
                    "checksum": z_k["checksum"],
                    "deterministic": True,
                }
            )

        print(
            f"  C median={c_1t['median_ms']:.2f} ms ({art['c_binary_bytes']/1024:.1f} KB) | "
            f"Zed median={zed_1t['median_ms']:.2f} ms ({art['zed_binary_bytes']/1024:.1f} KB) | "
            f"Zed/C={ratio_zed_over_c:.2f}x | chk={zed_1t['checksum']} [PARITY OK]"
        )

        results_list.append(
            {
                "id": bid,
                "label": spec["label"],
                "short_label": spec["short_label"],
                "domain": spec["domain"],
                "n": n_arg,
                "parity_ok": parity_ok,
                "checksum": zed_1t["checksum"],
                "sha256": zed_1t["sha256"],
                "stdout": zed_1t["stdout"].strip(),
                "c": {
                    "median_ms": c_1t["median_ms"],
                    "mean_ms": c_1t["mean_ms"],
                    "min_ms": c_1t["min_ms"],
                    "p95_ms": c_1t["p95_ms"],
                    "samples_ms": c_1t["samples_ms"],
                    "binary_bytes": art["c_binary_bytes"],
                },
                "zed": {
                    "median_ms": zed_1t["median_ms"],
                    "mean_ms": zed_1t["mean_ms"],
                    "min_ms": zed_1t["min_ms"],
                    "p95_ms": zed_1t["p95_ms"],
                    "samples_ms": zed_1t["samples_ms"],
                    "binary_bytes": art["zed_binary_bytes"],
                    "leaked_symbols": art["zed_leaked_symbols"],
                },
                "zed_over_c_ratio": round(ratio_zed_over_c, 4),
                "speedup_vs_c": round(speedup_vs_c, 4),
                "scaling": scaling_rows,
            }
        )

    geomean_zed_over_c = math.exp(sum(math.log(r) for r in ratios) / len(ratios))
    payload = {
        "schema": "zed-benchmarks.ml.v1",
        "generated_utc": datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "mode": args.mode,
        "samples": args.samples,
        "warmup": args.warmup,
        "host": {
            "os": platform.system(),
            "arch": platform.machine(),
            "cpu_model": cpu_model_name(),
            "cpu_count": max_cpus,
        },
        "toolchains": {
            "zed": tool_version([zedc, "--version"]),
            "c": tool_version(["gcc", "--version"]),
        },
        "thread_counts": thread_counts,
        "summary": {
            "benchmarks_passed": len(results_list),
            "parity_all_ok": all(r["parity_ok"] for r in results_list),
            "all_binaries_under_1mb": all(r["zed"]["binary_bytes"] < MAX_BINARY_BYTES for r in results_list),
            "zero_leaked_symbols": all(r["zed"]["leaked_symbols"] == 0 for r in results_list),
            "geomean_zed_over_c": round(geomean_zed_over_c, 4),
        },
        "benchmarks": results_list,
    }

    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(payload, indent=2) + "\n", encoding="utf-8")
    out_disp = args.out.relative_to(ROOT) if args.out.is_relative_to(ROOT) else args.out
    print(f"\nWrote {out_disp} (geomean Zed/C = {geomean_zed_over_c:.2f}x)")
    if not args.no_charts:
        plot_script = ROOT / "scripts" / "plot_ml_charts.py"
        if plot_script.is_file():
            uv_bin = shutil.which("uv")
            cmd = (
                [
                    uv_bin,
                    "run",
                    "--with",
                    "matplotlib",
                    "--with",
                    "seaborn",
                    "python3",
                    "-W",
                    "error",
                    str(plot_script),
                ]
                if uv_bin
                else [os.environ.get("PYTHON", "python3"), "-W", "error", str(plot_script)]
            ) + ["--input", str(args.out), "--out-dir", str(args.charts_dir)]
            env = os.environ.copy()
            env.setdefault("MPLBACKEND", "Agg")
            subprocess.run(cmd, cwd=ROOT, env=env, check=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
