#!/usr/bin/env python3
"""Reproducible pinned-core cross-language benchmark measurement runner.

Captures:
  - Wall-clock median, min, max, and IQR across multi-sample runs
  - Optional warm steady-state execution time (for Java and Julia via ZED_BENCH_WARM_ITERS)
  - Hardware PMU counters via `perf stat` (instructions, cycles, branch-misses, cache-misses)
  - Peak resident set size (RSS in KiB) via `/usr/bin/time -v`
  - Stripped executable size in bytes for native compiled binaries
  - Strict stdout SHA-256 verification against manifest.json on every single run

Usage:
  python3 scripts/run_bench.py --mode smoke --samples 3 --no-build --out results/smoke.json
"""

import argparse
import datetime
import hashlib
import json
import os
import platform
import re
import shutil
import statistics
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MANIFEST_PATH = ROOT / "manifest.json"
BUILD_DIR = ROOT / "build"

NATIVE_LANGS = {"c", "cpp", "rust", "go", "zed"}
WARM_SUPPORTED_LANGS = {"java", "julia"}
PMU_EVENTS = ["instructions:u", "cycles:u", "branch-misses:u", "cache-misses:u"]


def resolve_zedc() -> str:
    env_zedc = os.environ.get("ZEDC", "").strip()
    if env_zedc:
        return env_zedc
    found = shutil.which("zedc")
    if found:
        return found
    for rel in ("build/cargo/release/zedc", "target/release/zedc"):
        sibling = ROOT.parent / "zedc" / rel
        if sibling.is_file():
            return str(sibling)
    return "zedc"


def load_manifest() -> dict:
    with MANIFEST_PATH.open("r", encoding="utf-8") as fh:
        return json.load(fh)


def resolve_cmd(template: list[str], bench: str, n_val: int) -> list[str]:
    repl = {
        "{root}": str(ROOT),
        "{build}": str(BUILD_DIR),
        "{bench}": bench,
        "{n}": str(n_val),
    }
    out = []
    for tok in template:
        for k, v in repl.items():
            tok = tok.replace(k, v)
        out.append(tok)
    return out


def maybe_pin(cmd: list[str], pin_cores: str | None) -> list[str]:
    if pin_cores:
        if not shutil.which("taskset"):
            raise RuntimeError(f"--pin-cores {pin_cores!r} requested, but `taskset` is not in PATH")
        return ["taskset", "-c", pin_cores] + cmd
    return cmd


def make_run_env(threads: int | None, extra: dict[str, str] | None = None) -> dict[str, str]:
    env = os.environ.copy()
    if threads is not None and threads > 0:
        env["ZED_THREADS"] = str(threads)
        env["ZED_RT_WORKERS"] = str(threads)
    if extra:
        env.update(extra)
    return env


def expected_artifact_and_source(bench: str, lang: str) -> tuple[Path | None, Path | None]:
    src_map = {
        "c": ROOT / "benchmarks" / bench / "c" / "main.c",
        "cpp": ROOT / "benchmarks" / bench / "cpp" / "main.cpp",
        "rust": ROOT / "benchmarks" / bench / "rust" / "main.rs",
        "go": ROOT / "benchmarks" / bench / "go" / "main.go",
        "java": ROOT / "benchmarks" / bench / "java" / "Main.java",
        "julia": ROOT / "benchmarks" / bench / "julia" / "main.jl",
        "python": ROOT / "benchmarks" / bench / "python" / "main.py",
        "zed": ROOT / "benchmarks" / bench / "zed" / "main.zed",
    }
    if lang in NATIVE_LANGS:
        return BUILD_DIR / bench / lang, src_map.get(lang)
    if lang == "java":
        return BUILD_DIR / bench / "java" / "Main.class", src_map.get(lang)
    return None, src_map.get(lang)


def verify_build_artifact(bench: str, lang: str) -> None:
    artifact, src = expected_artifact_and_source(bench, lang)
    if artifact is None:
        return
    if not artifact.is_file():
        raise FileNotFoundError(
            f"--no-build specified, but compiled artifact is missing: {artifact} "
            f"(re-run without --no-build to compile {bench}/{lang})"
        )
    if src and src.is_file() and src.stat().st_mtime > artifact.stat().st_mtime:
        print(
            f"  WARN [{bench}/{lang}] stale binary detected: {src.name} is newer than {artifact}",
            file=sys.stderr,
        )


def build_target(manifest: dict, bench: str, lang: str) -> None:
    lang_cfg = manifest["languages"][lang]
    build_tmpl = lang_cfg.get("build_cmd")
    if not build_tmpl:
        return
    (BUILD_DIR / bench).mkdir(parents=True, exist_ok=True)
    if lang == "java":
        (BUILD_DIR / bench / "java").mkdir(parents=True, exist_ok=True)
    cmd = resolve_cmd(build_tmpl, bench, 0)
    if lang == "zed" and cmd and cmd[0] == "zedc":
        cmd[0] = resolve_zedc()
        if "--dot-assign" not in cmd:
            cmd.insert(2, "--dot-assign")
    proc = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True)
    if proc.returncode != 0:
        tail = (proc.stderr or proc.stdout or "").strip()[-1200:]
        raise RuntimeError(f"build failed for {bench}/{lang} (exit {proc.returncode}): {' '.join(cmd)}\n{tail}")


def stripped_binary_size(bench: str, lang: str) -> int | None:
    if lang not in NATIVE_LANGS:
        return None
    bin_path = BUILD_DIR / bench / lang
    if not bin_path.exists():
        return None
    strip_bin = shutil.which("strip")
    if not strip_bin:
        return bin_path.stat().st_size
    with tempfile.TemporaryDirectory() as tmp:
        copy_path = Path(tmp) / bin_path.name
        shutil.copy2(bin_path, copy_path)
        res = subprocess.run([strip_bin, str(copy_path)], capture_output=True)
        if res.returncode == 0:
            return copy_path.stat().st_size
        return bin_path.stat().st_size


def run_wall_sample(
    cmd: list[str],
    pin_cores: str | None,
    env: dict[str, str] | None = None,
    timeout_s: float | None = None,
) -> tuple[float, bytes, bytes]:
    full_cmd = maybe_pin(cmd, pin_cores)
    t0 = time.perf_counter_ns()
    proc = subprocess.run(
        full_cmd,
        cwd=ROOT,
        env=env,
        capture_output=True,
        timeout=timeout_s,
    )
    elapsed_ms = (time.perf_counter_ns() - t0) / 1e6
    if proc.returncode != 0:
        tail = proc.stderr.decode("utf-8", errors="replace")[-1000:]
        raise RuntimeError(f"command failed (exit {proc.returncode}): {' '.join(full_cmd)}\n{tail}")
    return elapsed_ms, proc.stdout, proc.stderr


def measure_rss_kib(
    cmd: list[str],
    pin_cores: str | None,
    env: dict[str, str] | None = None,
    timeout_s: float | None = None,
) -> int | None:
    time_bin = shutil.which("/usr/bin/time") or shutil.which("time")
    if time_bin and Path(time_bin).exists():
        full_cmd = maybe_pin([time_bin, "-v"] + cmd, pin_cores)
        proc = subprocess.run(
            full_cmd,
            cwd=ROOT,
            env=env,
            capture_output=True,
            timeout=timeout_s,
        )
        if proc.returncode != 0:
            tail = proc.stderr.decode("utf-8", errors="replace")[-1000:]
            raise RuntimeError(f"RSS measurement failed (exit {proc.returncode}): {' '.join(full_cmd)}\n{tail}")
        stderr_text = proc.stderr.decode("utf-8", errors="replace")
        m = re.search(r"Maximum resident set size \(kbytes\):\s*(\d+)", stderr_text)
        return int(m.group(1)) if m else None
    if not hasattr(os, "wait4"):
        return None
    full_cmd = maybe_pin(cmd, pin_cores)
    with tempfile.TemporaryFile() as out_f, tempfile.TemporaryFile() as err_f:
        proc = subprocess.Popen(full_cmd, cwd=ROOT, env=env, stdout=out_f, stderr=err_f)
        _, status, ru = os.wait4(proc.pid, 0)
        rc = os.waitstatus_to_exitcode(status)
        if rc != 0:
            err_f.seek(0)
            tail = err_f.read().decode("utf-8", errors="replace")[-1000:]
            raise RuntimeError(f"RSS measurement failed (exit {rc}): {' '.join(full_cmd)}\n{tail}")
        rss = int(ru.ru_maxrss)
        return (rss // 1024) if sys.platform == "darwin" else rss


def measure_perf_pmu(
    cmd: list[str],
    pin_cores: str | None,
    env: dict[str, str] | None = None,
    timeout_s: float | None = None,
) -> dict[str, int] | None:
    perf_bin = shutil.which("perf")
    if not perf_bin:
        return None
    perf_cmd = [perf_bin, "stat", "-x,", "-e", ",".join(PMU_EVENTS), "--"] + cmd
    full_cmd = maybe_pin(perf_cmd, pin_cores)
    proc = subprocess.run(
        full_cmd,
        cwd=ROOT,
        env=env,
        capture_output=True,
        timeout=timeout_s,
    )
    if proc.returncode != 0:
        return None
    counters: dict[str, int] = {}
    for line in proc.stderr.decode("utf-8", errors="replace").splitlines():
        parts = line.split(",")
        if len(parts) < 3:
            continue
        raw_val, event_name = parts[0].strip(), parts[2].strip()
        if not raw_val or raw_val.startswith("<"):
            continue
        clean_event = event_name.split(":")[0]
        try:
            counters[clean_event] = int(raw_val)
        except ValueError:
            continue
    return counters or None


def summarize_samples(samples: list[float]) -> dict[str, float]:
    if not samples:
        raise ValueError("summarize_samples requires at least one sample")
    ordered = sorted(samples)
    median = statistics.median(ordered)
    if len(ordered) >= 4:
        qs = statistics.quantiles(ordered, n=4)
        iqr = qs[2] - qs[0]
    else:
        iqr = ordered[-1] - ordered[0]
    return {
        "median_ms": round(median, 3),
        "iqr_ms": round(iqr, 3),
        "min_ms": round(ordered[0], 3),
        "max_ms": round(ordered[-1], 3),
        "samples_ms": [round(x, 3) for x in samples],
    }


def collect_toolchain_versions() -> dict[str, str]:
    probes = {
        "c": ["gcc", "--version"],
        "cpp": ["g++", "--version"],
        "rust": ["rustc", "--version"],
        "go": ["go", "version"],
        "java": ["java", "-version"],
        "julia": ["julia", "--version"],
        "python": ["python3", "--version"],
        "zed": [resolve_zedc(), "--version"],
    }
    versions: dict[str, str] = {}
    for lang, cmd in probes.items():
        exe = cmd[0]
        if not (shutil.which(exe) or (Path(exe).is_file() and os.access(exe, os.X_OK))):
            continue
        proc = subprocess.run(cmd, capture_output=True, text=True)
        out = (proc.stdout or proc.stderr).strip().splitlines()
        if out:
            versions[lang] = out[0].strip()
    return versions


def fmt_int(val: int | None) -> str:
    return f"{val:,}" if val is not None else "—"


def fmt_ms(block: dict | None) -> str:
    if not block:
        return "—"
    return f"{block['median_ms']:.2f} ms (IQR {block['iqr_ms']:.2f})"


def fmt_kb(bytes_val: int | None) -> str:
    if bytes_val is None:
        return "—"
    return f"{bytes_val / 1024.0:.1f} KiB ({bytes_val:,} B)"


def invoke_plot_charts(
    bench_json: Path | None,
    scaling_json: Path | None,
    charts_dir: Path,
) -> bool:
    script = ROOT / "scripts" / "plot_charts.py"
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
            "--with",
            "pandas",
            "python3",
            "-W",
            "error",
            str(script),
            "--out-dir",
            str(charts_dir),
        ]
    else:
        cmd = [sys.executable, "-W", "error", str(script), "--out-dir", str(charts_dir)]
    if bench_json and bench_json.is_file():
        cmd += ["--bench-json", str(bench_json)]
    if scaling_json and scaling_json.is_file():
        cmd += ["--scaling-json", str(scaling_json)]
    plot_env = os.environ.copy()
    plot_env.setdefault("MPLBACKEND", "Agg")
    res = subprocess.run(cmd, cwd=ROOT, env=plot_env)
    if res.returncode != 0:
        print(f"  WARN: plot_charts.py exited with status {res.returncode}", file=sys.stderr)
    return res.returncode == 0


def _rel_posix(target: Path, base_dir: Path) -> str:
    return Path(os.path.relpath(target.resolve(), base_dir.resolve())).as_posix()


def render_markdown_report(
    report: dict,
    charts_rel: str | None = "charts",
    charts_dir: Path | None = None,
    docs_charts_rel: str | None = None,
    docs_charts_dir: Path | None = None,
) -> str:
    lines: list[str] = [
        f"# zed-benchmarks Report (`mode={report['mode']}`)",
        "",
        f"- **Timestamp (UTC):** `{report['timestamp_utc']}`",
        f"- **Host:** `{report['host']['platform']}` (`{report['host']['machine']}`, "
        f"`{report['host']['cpu_count']}` CPUs)",
        f"- **Samples:** `{report['samples']}` cold"
        + (f", `{report['warm_iters']}` warm-JIT iters" if report.get("warm_iters") else ""),
        f"- **Pinned cores:** `{report.get('pin_cores') or 'unpinned'}`",
        "",
        "## Toolchains",
        "",
        "| Language | Version |",
        "| --- | --- |",
    ]
    for lang, ver in report.get("toolchains", {}).items():
        lines.append(f"| `{lang}` | `{ver}` |")
    lines.append("")

    # Build summary comparison table (Zed vs. C & Python)
    summary_rows: list[str] = []
    wall_ratios: list[float] = []
    py_speedups: list[float] = []
    insn_ratios: list[float] = []
    zed_elfs: list[int] = []
    for bench, bdata in report.get("results", {}).items():
        lmap = bdata.get("languages", {})
        z = lmap.get("zed")
        c = lmap.get("c")
        py = lmap.get("python")
        if not (z and c):
            continue
        z_ms = (z.get("cold") or {}).get("median_ms")
        c_ms = (c.get("cold") or {}).get("median_ms")
        py_ms = (py.get("cold") or {}).get("median_ms") if py else None
        z_in = (z.get("pmu") or {}).get("instructions")
        c_in = (c.get("pmu") or {}).get("instructions")
        z_rss = z.get("peak_rss_kib")
        c_rss = c.get("peak_rss_kib")
        z_elf = z.get("stripped_binary_bytes")
        wr = (z_ms / c_ms) if (z_ms and c_ms) else None
        ps = (py_ms / z_ms) if (py_ms and z_ms) else None
        ir = (z_in / c_in) if (z_in and c_in) else None
        if wr:
            wall_ratios.append(wr)
        if ps:
            py_speedups.append(ps)
        if ir:
            insn_ratios.append(ir)
        if z_elf:
            zed_elfs.append(z_elf)
        rss_cell = (
            f"{z_rss:,} KiB ({c_rss:,} C)"
            if (z_rss is not None and c_rss is not None)
            else (f"{z_rss:,} KiB" if z_rss is not None else "—")
        )
        summary_rows.append(
            f"| `{bench}` | {z_ms:.2f} ms | {c_ms:.2f} ms | "
            + (f"**{wr:.2f}×**" if wr else "—")
            + " | "
            + (f"**{ps:.2f}×**" if ps else "—")
            + " | "
            + (f"{ir:.2f}×" if ir else "—")
            + f" | {rss_cell} | {fmt_kb(z_elf)} |"
        )

    if summary_rows:
        import math

        gm_wall = math.exp(sum(math.log(x) for x in wall_ratios) / len(wall_ratios)) if wall_ratios else None
        gm_py = math.exp(sum(math.log(x) for x in py_speedups) / len(py_speedups)) if py_speedups else None
        gm_insn = math.exp(sum(math.log(x) for x in insn_ratios) / len(insn_ratios)) if insn_ratios else None
        mean_elf = (sum(zed_elfs) / len(zed_elfs) / 1024.0) if zed_elfs else None
        lines.extend([
            "## Summary Comparison (Zed vs. GCC -O3 C)",
            "",
            "| Benchmark | Zed Wall (Median) | C Wall (Median) | Zed / C Wall | Python / Zed Speedup | Zed / C Insns | Peak RSS (Zed vs C) | Zed Stripped ELF |",
            "| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |",
            *summary_rows,
            f"| **Geometric mean** | — | — | "
            + (f"**{gm_wall:.2f}×**" if gm_wall else "—")
            + " | "
            + (f"**{gm_py:.2f}×**" if gm_py else "—")
            + " | "
            + (f"**{gm_insn:.2f}×**" if gm_insn else "—")
            + " | — | "
            + (f"**{mean_elf:.1f} KiB** (mean)" if mean_elf else "—")
            + " |",
            "",
        ])

    cdir = charts_dir if charts_dir is not None else (ROOT / "charts")
    if charts_rel:
        overview_blocks: list[str] = []
        for stem, alt in (
            ("overview_vs_c", "Cross-language overview relative to GCC -O3 C"),
            ("geomean_summary", "Overall geometric mean across all benchmarks relative to GCC -O3 C"),
            ("binary_size", "Standalone stripped native binary sizes"),
        ):
            if (cdir / f"{stem}.png").is_file():
                overview_blocks.extend([
                    f"![{alt}]({charts_rel}/{stem}.png)",
                    f"*Vector:* [{stem}.svg]({charts_rel}/{stem}.svg)",
                    "",
                ])
        if overview_blocks:
            lines.extend(["### Cross-Language Overview Charts (Seaborn)", "", *overview_blocks])
        if (cdir / "scaling_1to16.png").is_file():
            lines.extend([
                f"![Zed 1-to-16 physical-core scalability]({charts_rel}/scaling_1to16.png)",
                f"*Vector:* [scaling_1to16.svg]({charts_rel}/scaling_1to16.svg)",
                "",
            ])
        if (cdir / "multicore_speedup_curves.png").is_file():
            lines.extend([
                f"![Zed 1-to-16 core speedup curves]({charts_rel}/multicore_speedup_curves.png)",
                f"*Vector:* [multicore_speedup_curves.svg]({charts_rel}/multicore_speedup_curves.svg)",
                "",
            ])
        if (cdir / "multicore_efficiency_pmu.png").is_file():
            lines.extend([
                f"![Zed 1-to-16 core parallel efficiency and PMU overhead]({charts_rel}/multicore_efficiency_pmu.png)",
                f"*Vector:* [multicore_efficiency_pmu.svg]({charts_rel}/multicore_efficiency_pmu.svg)",
                "",
            ])
        ddir = docs_charts_dir if docs_charts_dir is not None else (ROOT / "docs" / "charts")
        if docs_charts_rel and (ddir / "ml_vs_c_bar.png").is_file():
            lines.extend([
                "### Pure-Zed ML Suite Charts (Seaborn)",
                "",
                f"![Pure-Zed ML benchmarks vs GCC -O3 C]({docs_charts_rel}/ml_vs_c_bar.png)",
                f"*Vector:* [ml_vs_c_bar.svg]({docs_charts_rel}/ml_vs_c_bar.svg)",
                "",
            ])
            if (ddir / "ml_scaling.png").is_file():
                lines.extend([
                    f"![Pure-Zed ML 1..N-core thread scaling]({docs_charts_rel}/ml_scaling.png)",
                    f"*Vector:* [ml_scaling.svg]({docs_charts_rel}/ml_scaling.svg)",
                    "",
                ])
            for ml_stem, ml_alt in (
                ("ml_llama_q4_gemv", "ml_llama_q4_gemv Zed AOT vs GCC -O3 C"),
                ("ml_torch_autograd", "ml_torch_autograd Zed AOT vs GCC -O3 C"),
                ("ml_jax_vmap_scan", "ml_jax_vmap_scan Zed AOT vs GCC -O3 C"),
            ):
                if (cdir / f"{ml_stem}.png").is_file():
                    lines.extend([
                        f"![{ml_alt}]({charts_rel}/{ml_stem}.png)",
                        f"*Vector:* [{ml_stem}.svg]({charts_rel}/{ml_stem}.svg)",
                        "",
                    ])
        arena_blocks: list[str] = []
        for stem, alt in (
            ("http_arena_throughput", "HttpArena throughput and relative performance vs C"),
            ("http_arena_latency_pmu", "HttpArena latency and hardware-PMU instructions per request"),
            ("http_arena_protocols", "HttpArena multi-protocol breakdown, 1-to-16 core scaling, ELF size and RSS"),
        ):
            if (cdir / f"{stem}.png").is_file():
                arena_blocks.extend([
                    f"![{alt}]({charts_rel}/{stem}.png)",
                    f"*Vector:* [{stem}.svg]({charts_rel}/{stem}.svg)",
                    "",
                ])
        if arena_blocks:
            lines.extend(["### HttpArena Multi-Protocol Charts (Seaborn)", "", *arena_blocks])

    for bench, bdata in report.get("results", {}).items():
        lines.extend([
            f"## `{bench}` (`N = {bdata['n']:,}`, domain `{bdata['domain']}`)",
            "",
            f"- **Verified stdout SHA-256:** `{bdata['verified_sha256']}`",
            "",
        ])
        if charts_rel and (cdir / f"{bench}.png").is_file():
            lines.extend([
                f"![{bench} comparison]({charts_rel}/{bench}.png)",
                f"*Vector:* [{bench}.svg]({charts_rel}/{bench}.svg)",
                "",
            ])
        lines.extend([
            "| Language | Cold Wall (Median) | Warm JIT | Retired Instructions | Cycles | "
            "Cache Misses | Peak RSS | Stripped ELF |",
            "| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |",
        ])
        for lang, entry in bdata.get("languages", {}).items():
            pmu = entry.get("pmu") or {}
            rss = entry.get("peak_rss_kib")
            rss_str = f"{rss:,} KiB" if rss is not None else "—"
            lines.append(
                f"| `{lang}` | {fmt_ms(entry.get('cold'))} | {fmt_ms(entry.get('warm'))} | "
                f"{fmt_int(pmu.get('instructions'))} | {fmt_int(pmu.get('cycles'))} | "
                f"{fmt_int(pmu.get('cache-misses'))} | {rss_str} | "
                f"{fmt_kb(entry.get('stripped_binary_bytes'))} |"
            )
        lines.append("")
    return "\n".join(lines)


def bench_langs(manifest: dict, bench: str, requested: list[str]) -> list[str]:
    allowed = manifest["benchmarks"][bench].get("languages")
    out: list[str] = []
    for lang in requested:
        if allowed is not None and lang not in allowed:
            continue
        src_rel = manifest["languages"][lang].get("source_rel", "")
        if src_rel and not (ROOT / "benchmarks" / bench / src_rel).exists():
            continue
        out.append(lang)
    return out


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Pinned-core cross-language benchmark measurement runner."
    )
    parser.add_argument("--mode", choices=["smoke", "bench"], default="smoke")
    parser.add_argument("--benches", default="", help="Comma-separated benchmark names")
    parser.add_argument("--langs", default="", help="Comma-separated language names")
    parser.add_argument("--samples", type=int, default=3, help="Cold wall-clock samples")
    parser.add_argument(
        "--warm-iters",
        type=int,
        default=2,
        help="In-process warmup iterations for Java/Julia warm timing (0 disables)",
    )
    parser.add_argument("--pin-cores", default="", help="Optional taskset CPU list")
    parser.add_argument(
        "--threads",
        type=int,
        default=1,
        help="Set ZED_THREADS and ZED_RT_WORKERS (default: 1 for single-core parity; 0 = inherit host default)",
    )
    parser.add_argument(
        "--warmup",
        type=int,
        default=0,
        help="Optional untimed warmup runs per (bench, lang) before cold samples (default: 0)",
    )
    parser.add_argument("--dry-run", action="store_true", help="Print resolved commands/env and exit without running")
    parser.add_argument("--no-build", action="store_true", help="Skip compilation step")
    parser.add_argument("--skip-pmu", action="store_true", help="Skip perf stat PMU capture")
    parser.add_argument("--timeout", type=float, default=300.0, help="Per-run timeout (s)")
    parser.add_argument("--out", default="", help="Output JSON path (default results/<mode>.json)")
    parser.add_argument(
        "--report",
        default="",
        help="Optional Markdown report output path (e.g. BENCHMARK_REPORT.md)",
    )
    parser.add_argument(
        "--merge-from",
        default="",
        help="Merge newly measured (bench, lang) results into an existing JSON baseline",
    )
    parser.add_argument(
        "--render-only",
        default="",
        help="Re-render Markdown report and Seaborn charts from an existing JSON without running",
    )
    parser.add_argument(
        "--charts-dir",
        default="charts",
        help="Directory for generated Seaborn PNG charts (default: charts)",
    )
    parser.add_argument(
        "--no-charts",
        action="store_true",
        help="Skip Seaborn chart regeneration",
    )
    args = parser.parse_args()

    if args.render_only:
        src_json = Path(args.render_only)
        if not src_json.is_file():
            raise FileNotFoundError(f"--render-only input JSON not found: {src_json}")
        report = json.loads(src_json.read_text(encoding="utf-8"))
        charts_dir = Path(args.charts_dir)
        docs_charts_dir = ROOT / "docs" / "charts"
        if not args.no_charts:
            scaling_json = ROOT / "results" / "scaling_1to16.json"
            if not invoke_plot_charts(src_json, scaling_json if scaling_json.is_file() else None, charts_dir):
                raise RuntimeError("Seaborn chart regeneration failed in scripts/plot_charts.py")
        if args.report:
            rep_path = Path(args.report)
            rep_path.parent.mkdir(parents=True, exist_ok=True)
            charts_rel = _rel_posix(charts_dir, rep_path.parent)
            docs_charts_rel = _rel_posix(docs_charts_dir, rep_path.parent) if docs_charts_dir.is_dir() else None
            rep_path.write_text(
                render_markdown_report(
                    report,
                    charts_rel=charts_rel,
                    charts_dir=charts_dir,
                    docs_charts_rel=docs_charts_rel,
                    docs_charts_dir=docs_charts_dir,
                ),
                encoding="utf-8",
            )
            print(f"RUN_BENCH_REPORT_OK report={rep_path}")
        return 0

    manifest = load_manifest()
    benches = (
        [b.strip() for b in args.benches.split(",") if b.strip()]
        if args.benches
        else list(manifest["benchmarks"].keys())
    )
    langs = (
        [l.strip() for l in args.langs.split(",") if l.strip()]
        if args.langs
        else [k for k, v in manifest["languages"].items() if v.get("status") == "active"]
    )
    if args.samples < 1:
        parser.error("--samples must be >= 1")
    pin_cores = args.pin_cores.strip() or None
    zed_threads = args.threads if args.threads > 0 else None
    run_env = make_run_env(zed_threads)

    if args.dry_run:
        print(
            f"DRY_RUN mode={args.mode} benches={','.join(benches)} langs={','.join(langs)} "
            f"pin_cores={pin_cores} zed_threads={zed_threads} samples={args.samples} warmup={args.warmup}"
        )
        for bench in benches:
            bcfg = manifest["benchmarks"][bench]
            n_val = bcfg["smoke_n"] if args.mode == "smoke" else bcfg["bench_n"]
            for lang in bench_langs(manifest, bench, langs):
                run_tmpl = manifest["languages"][lang].get("run_cmd")
                if not run_tmpl:
                    continue
                cmd = maybe_pin(resolve_cmd(run_tmpl, bench, n_val), pin_cores)
                print(f"  [{bench:16s} {lang:6s}] cmd={' '.join(cmd)}")
        return 0

    if not args.no_build:
        for bench in benches:
            for lang in bench_langs(manifest, bench, langs):
                build_target(manifest, bench, lang)
    else:
        for bench in benches:
            for lang in bench_langs(manifest, bench, langs):
                verify_build_artifact(bench, lang)

    report = {
        "schema_version": 1,
        "timestamp_utc": datetime.datetime.now(datetime.timezone.utc).isoformat(),
        "mode": args.mode,
        "samples": args.samples,
        "warm_iters": args.warm_iters,
        "pin_cores": pin_cores,
        "zed_threads": zed_threads,
        "host": {
            "platform": platform.platform(),
            "machine": platform.machine(),
            "cpu_count": os.cpu_count(),
        },
        "toolchains": collect_toolchain_versions(),
        "results": {},
    }

    for bench in benches:
        bcfg = manifest["benchmarks"][bench]
        n_val = bcfg["smoke_n"] if args.mode == "smoke" else bcfg["bench_n"]
        expected_sha = bcfg.get("smoke_sha256" if args.mode == "smoke" else "bench_sha256")
        bench_res: dict[str, dict] = {}
        ref_sha = expected_sha

        for lang in bench_langs(manifest, bench, langs):
            lcfg = manifest["languages"][lang]
            run_tmpl = lcfg.get("run_cmd")
            if not run_tmpl:
                continue
            cmd = resolve_cmd(run_tmpl, bench, n_val)
            for _ in range(max(0, args.warmup)):
                run_wall_sample(cmd, pin_cores, env=run_env, timeout_s=args.timeout)
            cold_samples: list[float] = []
            last_sha = ""
            for _ in range(args.samples):
                ms, stdout_bytes, _ = run_wall_sample(cmd, pin_cores, env=run_env, timeout_s=args.timeout)
                sha = hashlib.sha256(stdout_bytes).hexdigest()
                if ref_sha is None:
                    ref_sha = sha
                elif sha != ref_sha:
                    raise RuntimeError(
                        f"Stdout SHA-256 mismatch for {bench}/{lang} N={n_val}: "
                        f"got {sha}, expected {ref_sha}"
                    )
                last_sha = sha
                cold_samples.append(ms)

            warm_summary = None
            if args.warm_iters > 0 and lang in WARM_SUPPORTED_LANGS:
                warm_env = make_run_env(zed_threads, {"ZED_BENCH_WARM_ITERS": str(args.warm_iters)})
                warm_samples: list[float] = []
                for _ in range(args.samples):
                    _, stdout_bytes, stderr_bytes = run_wall_sample(
                        cmd, pin_cores, env=warm_env, timeout_s=args.timeout
                    )
                    sha = hashlib.sha256(stdout_bytes).hexdigest()
                    if sha != ref_sha:
                        raise RuntimeError(
                            f"Warm stdout SHA-256 mismatch for {bench}/{lang}: "
                            f"{sha} != {ref_sha}"
                        )
                    m = re.search(r"WARM_NS=(\d+)", stderr_bytes.decode("utf-8", errors="replace"))
                    if m:
                        warm_samples.append(int(m.group(1)) / 1e6)
                if warm_samples:
                    warm_summary = summarize_samples(warm_samples)

            rss_kib = measure_rss_kib(cmd, pin_cores, env=run_env, timeout_s=args.timeout)
            pmu = None if args.skip_pmu else measure_perf_pmu(cmd, pin_cores, env=run_env, timeout_s=args.timeout)
            bin_bytes = stripped_binary_size(bench, lang)

            entry = {
                "n": n_val,
                "stdout_sha256": last_sha,
                "cold": summarize_samples(cold_samples),
                "warm": warm_summary,
                "peak_rss_kib": rss_kib,
                "stripped_binary_bytes": bin_bytes,
                "pmu": pmu,
            }
            bench_res[lang] = entry
            warm_str = f" warm={warm_summary['median_ms']:.2f}ms" if warm_summary else ""
            rss_str = f" rss={rss_kib}KiB" if rss_kib is not None else " rss=N/A"
            pmu_str = f" insn={pmu['instructions']}" if pmu and "instructions" in pmu else ""
            bin_str = f" bin={bin_bytes}B" if bin_bytes is not None else ""
            print(
                f"  [{bench:16s} {lang:6s}] N={n_val:<7d} "
                f"cold={entry['cold']['median_ms']:8.2f}ms (iqr={entry['cold']['iqr_ms']:.2f}ms)"
                f"{warm_str}{rss_str}{bin_str}{pmu_str}"
            )

        report["results"][bench] = {
            "domain": bcfg["domain"],
            "n": n_val,
            "verified_sha256": ref_sha,
            "languages": bench_res,
        }

    if args.merge_from:
        if not Path(args.merge_from).is_file():
            raise FileNotFoundError(f"--merge-from JSON not found: {args.merge_from}")
        base = json.loads(Path(args.merge_from).read_text(encoding="utf-8"))
        merged_toolchains = dict(base.get("toolchains", {}))
        merged_toolchains.update(report["toolchains"])
        merged_results = dict(base.get("results", {}))
        for bench, bdata in report["results"].items():
            if bench in merged_results and merged_results[bench].get("n") == bdata["n"]:
                lmap = dict(merged_results[bench].get("languages", {}))
                lmap.update(bdata["languages"])
                merged_results[bench] = {**bdata, "languages": lmap}
            else:
                merged_results[bench] = bdata
        report["toolchains"] = merged_toolchains
        report["results"] = merged_results

    default_out = ROOT / "results" / ("bench_full.json" if args.mode == "bench" else f"{args.mode}.json")
    out_path = Path(args.out) if args.out else default_out
    out_path.parent.mkdir(parents=True, exist_ok=True)
    with out_path.open("w", encoding="utf-8") as fh:
        json.dump(report, fh, indent=2, sort_keys=False)
        fh.write("\n")
    charts_dir = Path(args.charts_dir)
    docs_charts_dir = ROOT / "docs" / "charts"
    if not args.no_charts:
        scaling_json = ROOT / "results" / "scaling_1to16.json"
        if not invoke_plot_charts(out_path, scaling_json if scaling_json.is_file() else None, charts_dir):
            raise RuntimeError("Seaborn chart regeneration failed in scripts/plot_charts.py")
    if args.report:
        rep_path = Path(args.report)
        rep_path.parent.mkdir(parents=True, exist_ok=True)
        charts_rel = _rel_posix(charts_dir, rep_path.parent)
        docs_charts_rel = _rel_posix(docs_charts_dir, rep_path.parent) if docs_charts_dir.is_dir() else None
        rep_path.write_text(
            render_markdown_report(
                report,
                charts_rel=charts_rel,
                charts_dir=charts_dir,
                docs_charts_rel=docs_charts_rel,
                docs_charts_dir=docs_charts_dir,
            ),
            encoding="utf-8",
        )
        print(f"RUN_BENCH_REPORT_OK report={rep_path}")
    print(f"RUN_BENCH_OK out={out_path}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
