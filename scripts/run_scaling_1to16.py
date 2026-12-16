#!/usr/bin/env python3
"""1-to-16 core hardware-PMU scalability curve harness for the Zed benchmark executables.

For every selected benchmark and every core count `k` (default `1, 2, 4, 8, 12, 16`; `--all-cores` sweeps
`1..=16`), each run is pinned with `taskset -c <k cpus>` (default `0-(k-1)`) and launched with
`ZED_THREADS=k` and `ZED_RT_WORKERS=k` (the worker override honoured by the current Zed runtime). Captures:

  - Wall-clock median, IQR, min, and max across `--samples` cold process runs
  - Peak RSS of the benchmark process itself via GNU `/usr/bin/time -f %M`
  - Hardware PMU counters via `perf stat -e instructions:u,cycles:u,cache-misses:u,branches:u,branch-misses:u`
    in a separate counting run; any multiplexed (`pct_running < 100%`) or uncounted event is rejected and
    retried, never extrapolated
  - `task-clock` (software event) to derive CPUs utilized `task-clock / wall`, exposing runtimes that
    never actually run on more than one core regardless of `k`
  - Derived IPC, speedup `T(1) / T(k)`, parallel efficiency `T(1) / (k * T(k))`, and instruction inflation
    `I(k) / I(1)`
  - Stdout SHA-256 of every single run, checked for `1 core == k cores` bit-identity and against the
    manifest digest

Writes structured JSON (default `results/scaling_1to16.json`) and an optional Markdown report with per-benchmark
tables, a cross-benchmark speedup matrix, an ASCII efficiency chart, and a Mermaid `xychart-beta` speedup curve
ready to embed in `BENCHMARK_REPORT.md`.

Usage:
  python3 scripts/run_scaling_1to16.py --quick --benches levenshtein_dp,nbody --cores 1,2 --base-core 4
  python3 scripts/run_scaling_1to16.py --mode bench --samples 5 --no-build \\
      --out results/scaling_1to16.json --report results/scaling_1to16.md
  python3 scripts/run_scaling_1to16.py --render-only results/scaling_1to16.json --report results/scaling_1to16.md
"""

import argparse
import datetime
import hashlib
import json
import os
import platform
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
DEFAULT_OUT = ROOT / "results" / "scaling_1to16.json"

DEFAULT_CORES = [1, 2, 4, 8, 12, 16]
ALL_CORES = list(range(1, 17))
PMU_EVENTS = ["instructions:u", "cycles:u", "cache-misses:u", "branches:u", "branch-misses:u"]
# Software event (no PMU counter, never multiplexed): CPU time summed over all threads, for CPUs utilized.
SW_EVENTS = ["task-clock"]
DEFAULT_THREAD_ENVS = ["ZED_THREADS", "ZED_RT_WORKERS"]


class HarnessError(RuntimeError):
    """Fatal harness configuration or verification failure."""


# --------------------------------------------------------------------------------------------------------
# Manifest, build, and command resolution
# --------------------------------------------------------------------------------------------------------


def load_manifest() -> dict:
    with MANIFEST_PATH.open("r", encoding="utf-8") as fh:
        return json.load(fh)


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


def resolve_cmd(template: list[str], bench: str, n_val: int) -> list[str]:
    repl = {"{root}": str(ROOT), "{build}": str(BUILD_DIR), "{bench}": bench, "{n}": str(n_val)}
    out = []
    for tok in template:
        for key, val in repl.items():
            tok = tok.replace(key, val)
        out.append(tok)
    return out


def resolve_variant_source(bench: str, lang: str, variant: str) -> tuple[str, Path, Path]:
    """Resolves `--variant <name|path>` to (variant_name, source_path, output_binary_path)."""
    cand = Path(variant)
    if cand.is_file():
        src = cand.resolve()
        vname = src.stem
    else:
        ext = ".zed" if lang == "zed" else (".c" if lang == "c" else f".{lang}")
        vdir = ROOT / "benchmarks" / bench / "variants"
        direct = vdir / (variant if variant.endswith(ext) else f"{variant}{ext}")
        if not direct.is_file():
            avail = sorted(f.stem for f in vdir.glob("*")) if vdir.is_dir() else []
            raise HarnessError(
                f"variant {variant!r} not found for {bench}/{lang} (expected {direct}; available: {avail})"
            )
        src = direct
        vname = src.stem
    out_bin = BUILD_DIR / bench / f"{lang}_{vname}"
    return vname, src, out_bin


def build_target(manifest: dict, bench: str, lang: str, variant: str = "") -> tuple[list[str], Path | None, str | None, Path | None]:
    """Builds the benchmark (or named variant) and returns (run_cmd_template, artifact_path, variant_name, source_path)."""
    (BUILD_DIR / bench).mkdir(parents=True, exist_ok=True)
    if variant:
        vname, src, out_bin = resolve_variant_source(bench, lang, variant)
        if src.suffix == ".zed":
            cmd = [
                resolve_zedc(),
                "build",
                "--dot-assign",
                "--strip",
                "--no-dwarf",
                "--opt",
                "speed",
                "-o",
                str(out_bin),
                str(src),
            ]
        elif src.suffix == ".c":
            cmd = [
                "gcc",
                "-O3",
                "-march=native",
                "-flto",
                "-ffp-contract=off",
                "-fopenmp",
                "-std=c11",
                str(src),
                "-o",
                str(out_bin),
                "-lm",
            ]
        else:
            raise HarnessError(f"unsupported variant source extension: {src}")
        proc = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True)
        if proc.returncode != 0:
            tail = (proc.stderr or proc.stdout or "").strip()[-1200:]
            raise HarnessError(f"variant build failed ({bench}/{vname}, exit {proc.returncode}): {' '.join(cmd)}\n{tail}")
        return [str(out_bin), "{n}"], out_bin, vname, src

    build_tmpl = manifest["languages"][lang].get("build_cmd")
    run_tmpl = manifest["languages"][lang]["run_cmd"]
    artifact = (BUILD_DIR / bench / lang) if lang in ("c", "cpp", "rust", "go", "zed") else None
    src_ext = {"c": "c/main.c", "cpp": "cpp/main.cpp", "rust": "rust/main.rs", "go": "go/main.go", "zed": "zed/main.zed"}.get(lang)
    src_path = (ROOT / "benchmarks" / bench / src_ext) if src_ext else None
    if not build_tmpl:
        return run_tmpl, artifact, None, src_path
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
        raise HarnessError(f"build failed ({bench}/{lang}, exit {proc.returncode}): {' '.join(cmd)}\n{tail}")
    return run_tmpl, artifact, None, src_path


def verify_artifact_ready(bench: str, lang: str, artifact: Path | None, src: Path | None) -> None:
    if artifact is None:
        return
    if not artifact.is_file():
        raise HarnessError(
            f"--no-build specified, but compiled binary is missing: {artifact} "
            f"(re-run without --no-build to build {bench}/{lang})"
        )
    if src and src.is_file() and src.stat().st_mtime > artifact.stat().st_mtime:
        print(
            f"  WARN [{bench}/{lang}] stale binary detected: {src.name} is newer than {artifact}",
            file=sys.stderr,
        )


# --------------------------------------------------------------------------------------------------------
# CPU topology and core-set selection
# --------------------------------------------------------------------------------------------------------


def parse_int_list(spec: str) -> list[int]:
    """Parses `1,2,4` or `1-4,8` into a sorted de-duplicated list of positive integers."""
    vals: set[int] = set()
    for part in spec.split(","):
        part = part.strip()
        if not part:
            continue
        if "-" in part:
            lo, hi = part.split("-", 1)
            vals.update(range(int(lo), int(hi) + 1))
        else:
            vals.add(int(part))
    return sorted(vals)


def parse_cpu_order(spec: str) -> list[int]:
    """Parses `0,2,4-7` preserving the given order (first k entries form the k-core set)."""
    order: list[int] = []
    for part in spec.split(","):
        part = part.strip()
        if not part:
            continue
        if "-" in part:
            lo, hi = part.split("-", 1)
            order.extend(range(int(lo), int(hi) + 1))
        else:
            order.append(int(part))
    if len(set(order)) != len(order):
        raise HarnessError(f"--cpu-order contains duplicate CPU ids: {spec}")
    return order


def cpu_list_str(cpus: list[int]) -> str:
    """Formats CPU ids as a compact `taskset -c` list (`0-3,8`)."""
    if not cpus:
        return ""
    ranges: list[str] = []
    start = prev = cpus[0]
    for c in cpus[1:]:
        if c == prev + 1:
            prev = c
            continue
        ranges.append(f"{start}-{prev}" if prev > start else f"{start}")
        start = prev = c
    ranges.append(f"{start}-{prev}" if prev > start else f"{start}")
    return ",".join(ranges)


def read_sys(path: str) -> str | None:
    try:
        return Path(path).read_text(encoding="utf-8").strip()
    except OSError:
        return None


def smt_sibling_conflicts(cpus: list[int]) -> list[list[int]]:
    """Returns groups of selected CPUs that share one physical core (SMT siblings)."""
    seen: dict[str, list[int]] = {}
    for c in cpus:
        sib = read_sys(f"/sys/devices/system/cpu/cpu{c}/topology/thread_siblings_list")
        if sib is None:
            continue
        seen.setdefault(sib, []).append(c)
    return [grp for grp in seen.values() if len(grp) > 1]


def host_info() -> dict:
    model = None
    try:
        for line in Path("/proc/cpuinfo").read_text(encoding="utf-8").splitlines():
            if line.startswith("model name"):
                model = line.split(":", 1)[1].strip()
                break
    except OSError:
        pass
    return {
        "platform": platform.platform(),
        "machine": platform.machine(),
        "cpu_model": model,
        "cpu_count": os.cpu_count(),
        "allowed_cpus": cpu_list_str(sorted(os.sched_getaffinity(0))),
        "scaling_governor_cpu0": read_sys("/sys/devices/system/cpu/cpu0/cpufreq/scaling_governor"),
        "perf_event_paranoid": read_sys("/proc/sys/kernel/perf_event_paranoid"),
        "nmi_watchdog": read_sys("/proc/sys/kernel/nmi_watchdog"),
    }


def select_cpus(k: int, cpu_order: list[int] | None, base_core: int) -> list[int]:
    if cpu_order:
        if k > len(cpu_order):
            raise HarnessError(f"--cpu-order lists {len(cpu_order)} CPUs but core count {k} was requested")
        return sorted(cpu_order[:k])
    return list(range(base_core, base_core + k))


# --------------------------------------------------------------------------------------------------------
# Measurement primitives
# --------------------------------------------------------------------------------------------------------


def run_wall_rss(
    cmd: list[str], cpus: str, env: dict[str, str], timeout_s: float
) -> tuple[float, int | None, bytes]:
    """Runs [cmd] pinned to [cpus] once; returns (wall ms, peak RSS KiB, stdout bytes).

    `taskset` wraps `/usr/bin/time -f %M` so `/usr/bin/time` measures the benchmark binary directly
    without `taskset` exec overhead (consistent with `run_perf`).
    """
    time_bin = "/usr/bin/time" if Path("/usr/bin/time").exists() else None
    if time_bin:
        with tempfile.NamedTemporaryFile(mode="r", suffix=".rss") as rss_fh:
            full = ["taskset", "-c", cpus, time_bin, "-f", "%M", "-o", rss_fh.name] + cmd
            t0 = time.perf_counter_ns()
            try:
                proc = subprocess.run(full, cwd=ROOT, env=env, capture_output=True, timeout=timeout_s)
            except subprocess.TimeoutExpired as exc:
                raise HarnessError(f"timeout after {timeout_s:.0f}s: {' '.join(cmd)}") from exc
            elapsed_ms = (time.perf_counter_ns() - t0) / 1e6
            if proc.returncode != 0:
                tail = proc.stderr.decode("utf-8", errors="replace")[-800:]
                raise HarnessError(f"exit {proc.returncode}: {' '.join(cmd)}\n{tail}")
            lines = [ln for ln in Path(rss_fh.name).read_text(encoding="utf-8").splitlines() if ln.strip()]
            rss = int(lines[-1]) if lines and lines[-1].strip().isdigit() else None
            return elapsed_ms, rss, proc.stdout
    full = ["taskset", "-c", cpus] + cmd
    if hasattr(os, "wait4"):
        with tempfile.TemporaryFile() as out_f, tempfile.TemporaryFile() as err_f:
            t0 = time.perf_counter_ns()
            proc = subprocess.Popen(full, cwd=ROOT, env=env, stdout=out_f, stderr=err_f)
            _, status, ru = os.wait4(proc.pid, 0)
            elapsed_ms = (time.perf_counter_ns() - t0) / 1e6
            rc = os.waitstatus_to_exitcode(status)
            out_f.seek(0)
            stdout = out_f.read()
            if rc != 0:
                err_f.seek(0)
                tail = err_f.read().decode("utf-8", errors="replace")[-800:]
                raise HarnessError(f"exit {rc}: {' '.join(cmd)}\n{tail}")
            raw_rss = int(ru.ru_maxrss)
            rss = (raw_rss // 1024) if sys.platform == "darwin" else raw_rss
            return elapsed_ms, rss, stdout
    t0 = time.perf_counter_ns()
    try:
        proc = subprocess.run(full, cwd=ROOT, env=env, capture_output=True, timeout=timeout_s)
    except subprocess.TimeoutExpired as exc:
        raise HarnessError(f"timeout after {timeout_s:.0f}s: {' '.join(cmd)}") from exc
    elapsed_ms = (time.perf_counter_ns() - t0) / 1e6
    if proc.returncode != 0:
        tail = proc.stderr.decode("utf-8", errors="replace")[-800:]
        raise HarnessError(f"exit {proc.returncode}: {' '.join(cmd)}\n{tail}")
    return elapsed_ms, None, proc.stdout


def parse_perf_csv(text: str) -> tuple[dict[str, float], list[str]]:
    """Parses `perf stat -x,` output; returns (counters, problems). Multiplexed events are problems."""
    counters: dict[str, int] = {}
    problems: list[str] = []
    for line in text.splitlines():
        parts = line.split(",")
        if len(parts) < 3 or line.startswith("#"):
            continue
        raw_val, event = parts[0].strip(), parts[2].strip()
        if not event:
            continue
        name = event.split(":")[0]
        if raw_val.startswith("<"):
            problems.append(f"{name}: {raw_val}")
            continue
        try:
            val = float(raw_val) if name in SW_EVENTS else int(raw_val)
        except ValueError:
            continue
        pct = None
        if len(parts) >= 5 and parts[4].strip():
            try:
                pct = float(parts[4])
            except ValueError:
                pct = None
        if pct is not None and pct < 100.0:
            problems.append(f"{name}: multiplexed ({pct:.2f}% running)")
        counters[name if name not in SW_EVENTS else f"{name}-ms"] = val
    for ev in PMU_EVENTS:
        if ev.split(":")[0] not in counters:
            problems.append(f"{ev.split(':')[0]}: missing")
    return counters, problems


def run_perf(
    cmd: list[str], cpus: str, env: dict[str, str], timeout_s: float, retries: int
) -> tuple[dict[str, int] | None, str | None, bytes | None, int]:
    """Runs [cmd] under `taskset -c [cpus] perf stat` (hardware PMU, inherited threads).

    `taskset` wraps `perf` so only the benchmark process tree is counted. Multiplexed or uncounted events
    are rejected and retried. Returns (counters or None, error or None, stdout, attempts used).
    """
    perf_bin = shutil.which("perf")
    if not perf_bin:
        return None, "perf not found", None, 0
    last_err = None
    for attempt in range(1, retries + 2):
        with tempfile.NamedTemporaryFile(mode="r", suffix=".csv") as csv_fh:
            perf_cmd = ["taskset", "-c", cpus, perf_bin, "stat", "-x,", "-o", csv_fh.name, "-e"]
            perf_cmd += [",".join(PMU_EVENTS + SW_EVENTS), "--"] + cmd
            proc = subprocess.run(perf_cmd, cwd=ROOT, env=env, capture_output=True, timeout=timeout_s)
            if proc.returncode != 0:
                last_err = f"perf exit {proc.returncode}: {proc.stderr.decode(errors='replace')[-400:]}"
                continue
            counters, problems = parse_perf_csv(Path(csv_fh.name).read_text(encoding="utf-8"))
        if problems:
            last_err = "; ".join(problems)
            continue
        return counters, None, proc.stdout, attempt
    return None, last_err, None, retries + 1


def summarize(samples: list[float]) -> dict:
    ordered = sorted(samples)
    if len(ordered) >= 4:
        q = statistics.quantiles(ordered, n=4)
        iqr = q[2] - q[0]
    else:
        iqr = ordered[-1] - ordered[0]
    return {
        "median_ms": round(statistics.median(ordered), 3),
        "iqr_ms": round(iqr, 3),
        "min_ms": round(ordered[0], 3),
        "max_ms": round(ordered[-1], 3),
        "samples_ms": [round(x, 3) for x in samples],
    }


def derive_metrics(points: list[dict]) -> None:
    """Fills speedup, efficiency, IPC, and instruction inflation relative to the smallest core count."""
    if not points:
        return
    base = points[0]
    t1 = base["wall"]["median_ms"] if base.get("wall") else None
    i1 = (base.get("pmu") or {}).get("instructions")
    k1 = base["cores"]
    for p in points:
        pmu = p.get("pmu") or {}
        insns, cycles = pmu.get("instructions"), pmu.get("cycles")
        p["ipc"] = round(insns / cycles, 3) if insns and cycles else None
        tk = p["wall"]["median_ms"] if p.get("wall") else None
        if t1 and tk:
            # Efficiency is normalized to the baseline core count k1 (k1 = 1 gives T(1) / (k * T(k))).
            p["speedup"] = round(t1 / tk, 3)
            p["efficiency"] = round((t1 * k1) / (p["cores"] * tk), 3)
        else:
            p["speedup"] = p["efficiency"] = None
        p["insn_inflation"] = round(insns / i1, 4) if insns and i1 else None
        tclk = pmu.get("task-clock-ms")
        p["cpus_utilized"] = round(tclk / tk, 3) if tclk and tk else None


# --------------------------------------------------------------------------------------------------------
# Markdown rendering
# --------------------------------------------------------------------------------------------------------


def fmt_int(v: int | None) -> str:
    return f"{v:,}" if v is not None else "—"


def fmt_f(v: float | None, digits: int = 2, suffix: str = "") -> str:
    return f"{v:.{digits}f}{suffix}" if v is not None else "—"


def ascii_bar(value: float | None, scale: float, width: int = 32) -> str:
    if value is None or scale <= 0:
        return ""
    filled = max(0, min(width, round(value / scale * width)))
    return "#" * filled + "." * (width - filled)


def render_markdown(
    report: dict,
    charts_rel: str | None = None,
    charts_dir: Path | None = None,
) -> str:
    cores = report["core_counts"]
    host = report["host"]
    lines = [
        f"# Zed 1-to-16 Core PMU Scalability (`mode={report['mode']}`)",
        "",
        f"- **Timestamp (UTC):** `{report['timestamp_utc']}`",
        f"- **Host:** `{host.get('cpu_model')}` (`{host.get('platform')}`, `{host.get('cpu_count')}` CPUs, "
        f"governor `{host.get('scaling_governor_cpu0')}`)",
        f"- **Language:** `{report['lang']}` | **Samples:** `{report['samples']}` wall runs + "
        f"`{report['pmu_runs']}` `perf stat` run per point | **Thread env:** "
        + ", ".join(f"`{e}=k`" for e in report["thread_envs"]),
        f"- **Pinning:** `taskset -c` CPU sets " + ", ".join(
            f"`k={k}: {report['cpu_sets'][str(k)]}`" for k in cores
        ),
        f"- **PMU events:** `{','.join(report['pmu_events'])}` (multiplexed runs rejected) + `task-clock` "
        "(CPUs utilized = task-clock / wall)",
        "",
    ]
    if charts_rel:
        cdir = charts_dir if charts_dir is not None else (ROOT / "charts")
        chart_lines: list[str] = []
        if (cdir / "scaling_1to16.png").is_file():
            chart_lines.extend([
                f"![Zed 1-to-16 Core Scalability Curve]({charts_rel}/scaling_1to16.png)",
                f"*Vector:* [scaling_1to16.svg]({charts_rel}/scaling_1to16.svg)",
                "",
            ])
        if (cdir / "multicore_speedup_curves.png").is_file():
            chart_lines.extend([
                f"![Zed 1-to-16 Core Speedup Curves]({charts_rel}/multicore_speedup_curves.png)",
                f"*Vector:* [multicore_speedup_curves.svg]({charts_rel}/multicore_speedup_curves.svg)",
                "",
            ])
        if (cdir / "multicore_efficiency_pmu.png").is_file():
            chart_lines.extend([
                f"![Zed 1-to-16 Core Parallel Efficiency and PMU Overhead]({charts_rel}/multicore_efficiency_pmu.png)",
                f"*Vector:* [multicore_efficiency_pmu.svg]({charts_rel}/multicore_efficiency_pmu.svg)",
                "",
            ])
        if chart_lines:
            lines.extend(["## Visual Overview (Seaborn)", "", *chart_lines])
    lines.extend([
        "## Speedup Matrix `T(1) / T(k)` (median wall)",
        "",
        "| Benchmark | " + " | ".join(f"k={k}" for k in cores) + f" | CPUs Utilized @ k={max(cores)} | Parity |",
        "| --- | " + " | ".join("---:" for _ in cores) + " | ---: | :---: |",
    ])
    for bench, bdata in report["results"].items():
        by_k = {p["cores"]: p for p in bdata["points"]}
        cells = [fmt_f(by_k[k].get("speedup"), 2, "×") if k in by_k else "—" for k in cores]
        parity = "✅" if bdata.get("parity_ok") else "❌"
        util = fmt_f(by_k.get(max(cores), {}).get("cpus_utilized"), 2)
        lines.append(f"| `{bench}` | " + " | ".join(cells) + f" | {util} | {parity} |")
    gm = report.get("geomean_speedup") or {}
    lines.append(
        "| **Geometric mean** | " + " | ".join(fmt_f(gm.get(str(k)), 2, "×") for k in cores) + " | — | — |"
    )
    lines.append("")

    # Mermaid speedup curve plus the ideal linear line.
    lines.extend([
        "## Scaling Curve",
        "",
        "```mermaid",
        "xychart-beta",
        f'    title "Zed speedup T(1)/T(k) vs. pinned cores ({report["mode"]})"',
        "    x-axis \"cores\" [" + ", ".join(str(k) for k in cores) + "]",
        f"    y-axis \"speedup\" 0 --> {max(cores)}",
        "    line [" + ", ".join(str(k) for k in cores) + "]",
    ])
    for bench, bdata in report["results"].items():
        by_k = {p["cores"]: p for p in bdata["points"]}
        vals = [by_k.get(k, {}).get("speedup") for k in cores]
        lines.append("    line [" + ", ".join(f"{v:.3f}" if v is not None else "0" for v in vals) + "]")
    lines.extend([
        "```",
        "",
        "Lines: ideal linear first, then one line per benchmark in matrix order.",
        "",
        "## Parallel Efficiency at Max Cores `T(1) / (k * T(k))`",
        "",
        "```text",
    ])
    kmax = max(cores)
    for bench, bdata in report["results"].items():
        by_k = {p["cores"]: p for p in bdata["points"]}
        eff = by_k.get(kmax, {}).get("efficiency")
        lines.append(f"{bench:18s} k={kmax:<2d} |{ascii_bar(eff, 1.0)}| {fmt_f(eff, 3)}")
    lines.extend(["```", ""])

    for bench, bdata in report["results"].items():
        lines.extend([
            f"## `{bench}` (`N = {bdata['n']:,}`)",
            "",
            f"- **Expected stdout SHA-256:** `{bdata.get('expected_sha256') or 'n/a'}`",
            f"- **1-core SHA-256:** `{bdata.get('sha256_1core')}` | **all core counts bit-identical:** "
            f"`{bdata.get('parity_ok')}`",
            "",
            "| Cores | Wall (Median) | IQR | Speedup | Efficiency | CPUs Utilized | Retired Insns | Cycles | "
            "IPC | Insn Inflation | Cache Misses | Branch Misses | Peak RSS | SHA == 1-core |",
            "| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | :---: |",
        ])
        for p in bdata["points"]:
            pmu = p.get("pmu") or {}
            wall = p.get("wall") or {}
            rss = p.get("peak_rss_kib")
            lines.append(
                f"| {p['cores']} | {fmt_f(wall.get('median_ms'), 2, ' ms')} | {fmt_f(wall.get('iqr_ms'), 2)} | "
                f"{fmt_f(p.get('speedup'), 2, '×')} | {fmt_f(p.get('efficiency'), 3)} | "
                f"{fmt_f(p.get('cpus_utilized'), 2)} | {fmt_int(pmu.get('instructions'))} | {fmt_int(pmu.get('cycles'))} | {fmt_f(p.get('ipc'), 2)} | "
                f"{fmt_f(p.get('insn_inflation'), 3, '×')} | {fmt_int(pmu.get('cache-misses'))} | "
                f"{fmt_int(pmu.get('branch-misses'))} | {fmt_int(rss)} KiB | "
                f"{'✅' if p.get('sha_matches_1core') else '❌'} |"
            )
            if p.get("pmu_error"):
                lines.append(f"| | PMU rejected: `{p['pmu_error']}` | | | | | | | | | | | | |")
        lines.append("")
    return "\n".join(lines)


# --------------------------------------------------------------------------------------------------------
# Driver
# --------------------------------------------------------------------------------------------------------


def geomean(vals: list[float]) -> float | None:
    vals = [v for v in vals if v and v > 0]
    if not vals:
        return None
    return round(statistics.geometric_mean(vals), 3)


def finalize(report: dict) -> None:
    gm: dict[str, float | None] = {}
    for k in report["core_counts"]:
        speedups = []
        for bdata in report["results"].values():
            for p in bdata["points"]:
                if p["cores"] == k and p.get("speedup"):
                    speedups.append(p["speedup"])
        gm[str(k)] = geomean(speedups)
    report["geomean_speedup"] = gm
    report["all_parity_ok"] = all(b.get("parity_ok") for b in report["results"].values())


def invoke_plot_scaling(scaling_json: Path, charts_dir: Path) -> bool:
    script = ROOT / "scripts" / "plot_charts.py"
    if not script.is_file():
        return False
    uv_bin = shutil.which("uv")
    cmd = (
        [uv_bin, "run", "--with", "matplotlib", "--with", "seaborn", "--with", "pandas", "python3", "-W", "error", str(script)]
        if uv_bin
        else [sys.executable, "-W", "error", str(script)]
    ) + ["--scaling-json", str(scaling_json), "--out-dir", str(charts_dir)]
    bench_json = ROOT / "results" / "bench_full.json"
    if bench_json.is_file():
        cmd += ["--bench-json", str(bench_json)]
    env = os.environ.copy()
    env.setdefault("MPLBACKEND", "Agg")
    res = subprocess.run(cmd, cwd=ROOT, env=env)
    if res.returncode != 0:
        print(f"  WARN: plot_charts.py exited with status {res.returncode}", file=sys.stderr)
    return res.returncode == 0


def write_outputs(
    report: dict,
    out_path: Path,
    report_path: Path | None,
    charts_dir: Path = ROOT / "charts",
    no_charts: bool = False,
) -> None:
    out_path.parent.mkdir(parents=True, exist_ok=True)
    with out_path.open("w", encoding="utf-8") as fh:
        json.dump(report, fh, indent=2)
        fh.write("\n")
    print(f"SCALING_JSON_OK out={out_path}")
    if not no_charts:
        invoke_plot_scaling(out_path, charts_dir)
    if report_path:
        report_path.parent.mkdir(parents=True, exist_ok=True)
        charts_rel = Path(os.path.relpath(charts_dir.resolve(), report_path.resolve().parent)).as_posix()
        md = render_markdown(report, charts_rel=charts_rel, charts_dir=charts_dir)
        report_path.write_text(md + "\n", encoding="utf-8")
        print(f"SCALING_REPORT_OK report={report_path}")


def main() -> int:
    ap = argparse.ArgumentParser(description="1-to-16 core hardware-PMU Zed scalability harness.")
    ap.add_argument("--mode", choices=["smoke", "bench"], default="bench")
    ap.add_argument("--quick", action="store_true", help="Light verification: smoke N, 1 wall sample")
    ap.add_argument("--benches", default="", help="Comma-separated benchmark names (default: all)")
    ap.add_argument("--lang", default="zed", help="Manifest language to scale (default: zed)")
    ap.add_argument(
        "--variant",
        default="",
        help="Optional benchmark variant name or path (e.g. zed_family_2d, zed_rows_tailrec, c_wavefront_omp)",
    )
    ap.add_argument("--cores", default="", help="Core counts, e.g. 1,2,4 or 1-16 (default 1,2,4,8,12,16)")
    ap.add_argument("--all-cores", action="store_true", help="Sweep every core count 1..=16")
    ap.add_argument("--base-core", type=int, default=0, help="First CPU id; k cores = base..base+k-1")
    ap.add_argument("--cpu-order", default="", help="Explicit CPU id order; k cores = first k entries")
    ap.add_argument("--samples", type=int, default=3, help="Wall-clock runs per point")
    ap.add_argument("--warmup", type=int, default=0, help="Untimed warmup runs per (bench, k) (default: 0)")
    ap.add_argument("--pmu-runs", type=int, default=1, help="perf stat runs per point (median kept)")
    ap.add_argument("--pmu-retries", type=int, default=2, help="Retries after a multiplexed perf run")
    ap.add_argument("--skip-pmu", action="store_true", help="Skip perf stat")
    ap.add_argument("--require-pmu", action="store_true", help="Fail if any point lacks clean PMU data")
    ap.add_argument("--allow-smt", action="store_true", help="Permit CPU sets containing SMT siblings")
    ap.add_argument(
        "--thread-env",
        default=",".join(DEFAULT_THREAD_ENVS),
        help="Comma-separated env vars set to k (default ZED_THREADS,ZED_RT_WORKERS)",
    )
    ap.add_argument("--no-build", action="store_true", help="Skip building the benchmark executables")
    ap.add_argument("--timeout", type=float, default=900.0, help="Per-run timeout (s)")
    ap.add_argument("--out", default=str(DEFAULT_OUT), help="Output JSON path")
    ap.add_argument("--report", default="", help="Optional Markdown report path")
    ap.add_argument("--charts-dir", default=str(ROOT / "charts"), help="Output directory for scaling PNG chart")
    ap.add_argument("--no-charts", action="store_true", help="Skip Seaborn chart regeneration")
    ap.add_argument("--dry-run", action="store_true", help="Validate topology/variant/commands and exit without running")
    ap.add_argument("--render-only", default="", help="Re-render --report and charts from an existing JSON file")
    args = ap.parse_args()
    if os.environ.get("ZED_BENCH_REQUIRE_PMU", "").strip().lower() in ("1", "true", "yes"):
        args.require_pmu = True

    charts_dir = Path(args.charts_dir)
    if args.render_only:
        src_json = Path(args.render_only)
        if not src_json.is_file():
            raise HarnessError(f"--render-only JSON not found: {src_json}")
        report = json.loads(src_json.read_text(encoding="utf-8"))
        if not args.no_charts:
            invoke_plot_scaling(src_json, charts_dir)
        if args.report:
            rep_path = Path(args.report)
            rep_path.parent.mkdir(parents=True, exist_ok=True)
            charts_rel = Path(os.path.relpath(charts_dir.resolve(), rep_path.resolve().parent)).as_posix()
            md = render_markdown(report, charts_rel=charts_rel, charts_dir=charts_dir)
            rep_path.write_text(md + "\n", encoding="utf-8")
            print(f"SCALING_REPORT_OK report={rep_path}")
        return 0

    if args.quick:
        args.mode = "smoke"
        args.samples = 1
    if args.samples < 1 or args.pmu_runs < 1:
        ap.error("--samples and --pmu-runs must be >= 1")

    manifest = load_manifest()
    if args.lang not in manifest["languages"]:
        ap.error(f"unknown --lang {args.lang}")
    benches = [b.strip() for b in args.benches.split(",") if b.strip()] or list(manifest["benchmarks"])
    for b in benches:
        if b not in manifest["benchmarks"]:
            ap.error(f"unknown benchmark {b}")
    if args.all_cores:
        core_counts = ALL_CORES
    elif args.cores:
        core_counts = parse_int_list(args.cores)
    else:
        core_counts = DEFAULT_CORES
    if not core_counts or core_counts[0] < 1:
        ap.error("core counts must be >= 1")
    cpu_order = parse_cpu_order(args.cpu_order) if args.cpu_order else None
    thread_envs = [e.strip() for e in args.thread_env.split(",") if e.strip()]

    allowed = os.sched_getaffinity(0)
    cpu_sets: dict[int, list[int]] = {}
    for k in core_counts:
        cpus = select_cpus(k, cpu_order, args.base_core)
        missing = [c for c in cpus if c not in allowed]
        if missing:
            raise HarnessError(
                f"k={k} needs CPUs {cpu_list_str(cpus)} but {cpu_list_str(missing)} are outside this process's "
                f"affinity {cpu_list_str(sorted(allowed))}; use --base-core / --cpu-order"
            )
        conflicts = smt_sibling_conflicts(cpus)
        if conflicts and not args.allow_smt:
            raise HarnessError(
                f"k={k} CPU set {cpu_list_str(cpus)} contains SMT siblings {conflicts}; pick one hardware "
                "thread per physical core (see `lscpu -e`) or pass --allow-smt"
            )
        cpu_sets[k] = cpus

    if args.variant and args.lang == "c" and "OMP_NUM_THREADS" not in thread_envs:
        thread_envs.append("OMP_NUM_THREADS")

    if args.dry_run:
        print(
            f"DRY_RUN mode={args.mode} lang={args.lang} variant={args.variant or 'default'} "
            f"benches={','.join(benches)} cores={','.join(map(str, core_counts))} "
            f"thread_envs={','.join(thread_envs)}"
        )
        for b in benches:
            bcfg = manifest["benchmarks"][b]
            n_val = bcfg["smoke_n" if args.mode == "smoke" else "bench_n"]
            if args.variant:
                vname, src, out_bin = resolve_variant_source(b, args.lang, args.variant)
                base_cmd = [str(out_bin), str(n_val)]
                print(f"  [{b:16s}] variant={vname} src={src.relative_to(ROOT) if src.is_relative_to(ROOT) else src}")
            else:
                base_cmd = resolve_cmd(manifest["languages"][args.lang]["run_cmd"], b, n_val)
            for k in core_counts:
                cpus = cpu_list_str(cpu_sets[k])
                envs = " ".join(f"{e}={k}" for e in thread_envs)
                print(f"    k={k:2d} cpus={cpus:>6s} {envs} taskset -c {cpus} {' '.join(base_cmd)}")
        return 0

    bench_run_info: dict[str, tuple[list[str], str | None, Path | None]] = {}
    for b in benches:
        if not args.no_build:
            rtmpl, _art, vname, src = build_target(manifest, b, args.lang, variant=args.variant)
        else:
            if args.variant:
                vname, src, art = resolve_variant_source(b, args.lang, args.variant)
                rtmpl = [str(art), "{n}"]
            else:
                vname = None
                rtmpl = manifest["languages"][args.lang]["run_cmd"]
                art = (BUILD_DIR / b / args.lang) if args.lang in ("c", "cpp", "rust", "go", "zed") else None
                src_ext = {"c": "c/main.c", "cpp": "cpp/main.cpp", "rust": "rust/main.rs", "go": "go/main.go", "zed": "zed/main.zed"}.get(args.lang)
                src = (ROOT / "benchmarks" / b / src_ext) if src_ext else None
            verify_artifact_ready(b, args.lang, art, src)
        bench_run_info[b] = (rtmpl, vname, src)
    report = {
        "schema_version": 1,
        "kind": "scaling_1to16",
        "timestamp_utc": datetime.datetime.now(datetime.timezone.utc).isoformat(),
        "mode": args.mode,
        "lang": args.lang,
        "variant": args.variant or None,
        "samples": args.samples,
        "warmup": args.warmup,
        "pmu_runs": 0 if args.skip_pmu else args.pmu_runs,
        "pmu_events": PMU_EVENTS,
        "thread_envs": thread_envs,
        "core_counts": core_counts,
        "cpu_sets": {str(k): cpu_list_str(v) for k, v in cpu_sets.items()},
        "host": host_info(),
        "results": {},
    }

    failures = 0
    for bench in benches:
        bcfg = manifest["benchmarks"][bench]
        n_val = bcfg["smoke_n" if args.mode == "smoke" else "bench_n"]
        expected = bcfg.get("smoke_sha256" if args.mode == "smoke" else "bench_sha256")
        run_tmpl, vname, src_path = bench_run_info[bench]
        base_cmd = resolve_cmd(run_tmpl, bench, n_val)
        points: list[dict] = []
        sha_1core = None
        for k in core_counts:
            cpus = cpu_list_str(cpu_sets[k])
            env = os.environ.copy()
            for name in thread_envs:
                env[name] = str(k)
            cmd = ["taskset", "-c", cpus] + base_cmd
            for _ in range(max(0, args.warmup)):
                run_wall_rss(base_cmd, cpus, env, args.timeout)
            walls: list[float] = []
            rss_vals: list[int] = []
            shas: set[str] = set()
            for _ in range(args.samples):
                ms, rss, stdout = run_wall_rss(base_cmd, cpus, env, args.timeout)
                walls.append(ms)
                if rss is not None:
                    rss_vals.append(rss)
                shas.add(hashlib.sha256(stdout).hexdigest())

            pmu = None
            pmu_err = None
            pmu_attempts = 0
            if not args.skip_pmu:
                runs: list[dict[str, int]] = []
                for _ in range(args.pmu_runs):
                    counters, err, stdout, attempts = run_perf(
                        base_cmd, cpus, env, args.timeout, args.pmu_retries
                    )
                    pmu_attempts += attempts
                    if counters is None:
                        pmu_err = err
                        break
                    runs.append(counters)
                    shas.add(hashlib.sha256(stdout or b"").hexdigest())
                if runs and pmu_err is None:
                    pmu = {}
                    for key in runs[0]:
                        med = statistics.median(r[key] for r in runs)
                        pmu[key] = round(med, 3) if key.endswith("-ms") else int(med)

            if len(shas) != 1:
                raise HarnessError(f"{bench} k={k}: nondeterministic stdout across runs: {sorted(shas)}")
            sha = next(iter(shas))
            if sha_1core is None:
                sha_1core = sha
            root_prefix = str(ROOT) + os.sep
            clean_cmd = [tok.replace(root_prefix, "") for tok in cmd]
            point = {
                "cores": k,
                "cpus": cpus,
                "command": ["env"] + [f"{e}={k}" for e in thread_envs] + clean_cmd,
                "wall": summarize(walls),
                "peak_rss_kib": max(rss_vals) if rss_vals else None,
                "pmu": pmu,
                "pmu_error": pmu_err,
                "pmu_attempts": pmu_attempts,
                "stdout_sha256": sha,
                "sha_matches_1core": sha == sha_1core,
                "sha_matches_manifest": (sha == expected) if expected else None,
            }
            points.append(point)
            if pmu_err:
                failures += 1 if args.require_pmu else 0
            ipc = (
                f" ipc={pmu['instructions'] / pmu['cycles']:.2f}"
                f" cpus_util={pmu.get('task-clock-ms', 0.0) / point['wall']['median_ms']:.2f}"
                if pmu and pmu.get("cycles")
                else (f" pmu_error='{pmu_err}'" if pmu_err else "")
            )
            print(
                f"  [{bench:16s} k={k:2d} cpus={cpus:>6s}] wall={point['wall']['median_ms']:9.2f}ms "
                f"(iqr={point['wall']['iqr_ms']:.2f}) rss={point['peak_rss_kib']}KiB"
                f"{ipc} sha_ok={point['sha_matches_1core'] and point['sha_matches_manifest'] is not False}",
                flush=True,
            )

        derive_metrics(points)
        parity = all(p["sha_matches_1core"] for p in points) and all(
            p["sha_matches_manifest"] is not False for p in points
        )
        if not parity:
            failures += 1
        report["results"][bench] = {
            "domain": bcfg.get("domain"),
            "n": n_val,
            "variant": vname,
            "source_path": str(src_path.relative_to(ROOT)) if (src_path and src_path.is_relative_to(ROOT)) else (str(src_path) if src_path else None),
            "expected_sha256": expected,
            "sha256_1core": sha_1core,
            "parity_ok": parity,
            "points": points,
        }

    finalize(report)
    write_outputs(
        report,
        Path(args.out),
        Path(args.report) if args.report else None,
        charts_dir=charts_dir,
        no_charts=args.no_charts,
    )
    if failures:
        print(f"SCALING_FAILED failures={failures}", file=sys.stderr)
        return 1
    print(f"SCALING_OK benches={len(benches)} core_counts={','.join(map(str, core_counts))}")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except HarnessError as exc:
        print(f"SCALING_ERROR {exc}", file=sys.stderr)
        sys.exit(2)
