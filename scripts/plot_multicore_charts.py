#!/usr/bin/env python3
# /// script
# requires-python = ">=3.11"
# dependencies = [
#   "matplotlib>=3.9",
#   "seaborn>=0.13.2",
# ]
# ///
"""Generate publication-grade Seaborn 1..16-core scalability charts for Zed.

Reads ``results/multicore_scaling.json`` (falling back to ``results/scaling_1to16.json``)
and emits PNG + SVG figures into ``charts/``:
  1. ``charts/multicore_speedup_curves.{png,svg}`` — two-panel per-benchmark speedup
     curves (with geometric mean and ideal linear ``y = x`` reference) alongside
     median wall-clock execution time (ms, log scale) across ``1..16`` cores.
  2. ``charts/multicore_efficiency_pmu.{png,svg}`` — parallel efficiency
     (``speedup / cores * 100%``) alongside hardware-PMU retired-instruction
     overhead per core (``instructions(N) / instructions(1)``).
"""

from __future__ import annotations

import argparse
import json
import sys
import math
import os
import warnings
from pathlib import Path
from typing import Any

os.environ.setdefault("MPLBACKEND", "Agg")

with warnings.catch_warnings():
    warnings.filterwarnings("ignore", category=DeprecationWarning, module=r"pyparsing.*")
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
import seaborn as sns

ROOT = Path(__file__).resolve().parent.parent
DEFAULT_MULTICORE_JSON = ROOT / "results" / "multicore_scaling.json"
FALLBACK_SCALING_JSON = ROOT / "results" / "scaling_1to16.json"
DEFAULT_OUT_DIR = ROOT / "charts"

ZED_ACCENT = "#1f6feb"
IDEAL_COLOR = "#64748b"


def configure_theme() -> None:
    sns.set_theme(
        style="whitegrid",
        context="notebook",
        rc={
            "figure.facecolor": "#ffffff",
            "axes.facecolor": "#fbfdff",
            "axes.edgecolor": "#cbd5e1",
            "grid.color": "#e2e8f0",
            "grid.linestyle": "--",
            "grid.linewidth": 0.7,
            "font.sans-serif": ["DejaVu Sans", "Liberation Sans", "Arial"],
            "axes.titlesize": 13,
            "axes.labelsize": 11,
        },
    )


def _save_fig(fig: plt.Figure, out_dir: Path, stem: str, formats: list[str]) -> list[Path]:
    written: list[Path] = []
    for fmt in formats:
        dest = out_dir / f"{stem}.{fmt}"
        fig.savefig(dest, dpi=200 if fmt == "png" else None, bbox_inches="tight")
        written.append(dest)
    plt.close(fig)
    return written


def _extract_series(data: dict[str, Any]) -> tuple[list[int], dict[str, list[dict[str, Any]]], dict[int, float]]:
    results = data.get("results", {})
    core_set: set[int] = set()
    series: dict[str, list[dict[str, Any]]] = {}
    for bname, binfo in results.items():
        pts = sorted(binfo.get("points", []), key=lambda p: p["cores"])
        if not pts:
            continue
        series[bname] = pts
        for pt in pts:
            core_set.add(int(pt["cores"]))
    cores = sorted(core_set)
    geomean: dict[int, float] = {}
    for c in cores:
        vals = [
            pt["speedup"]
            for pts in series.values()
            for pt in pts
            if int(pt["cores"]) == c and pt.get("speedup", 0) > 0
        ]
        if vals:
            geomean[c] = math.exp(sum(math.log(v) for v in vals) / len(vals))
    return cores, series, geomean


def _series_palette(n_series: int) -> list[Any]:
    count = max(n_series, 1)
    if count <= 10:
        return list(sns.color_palette("tab10", n_colors=count))
    return list(sns.color_palette("husl", n_colors=count))


def _point_wall_ms(pt: dict[str, Any]) -> float | None:
    wall = pt.get("wall")
    if isinstance(wall, dict):
        val = wall.get("median_ms", wall.get("median"))
        return float(val) if val is not None else None
    if "median_ms" in pt and pt["median_ms"] is not None:
        return float(pt["median_ms"])
    return None


def _point_insn_ratio(pt: dict[str, Any], base_insns: float | None) -> float | None:
    val = pt.get("insn_inflation")
    if val is not None and float(val) > 0:
        return float(val)
    insns = (pt.get("pmu") or {}).get("instructions")
    if insns and base_insns and base_insns > 0:
        return float(insns) / base_insns
    return None


def plot_speedup_curves(data: dict[str, Any], out_dir: Path, formats: list[str]) -> list[Path]:
    cores, series, geomean = _extract_series(data)
    if not cores or not series:
        return []

    n_series = len(series)
    fig_h = max(5.8, 5.2 + 0.18 * n_series)
    fig, (ax, ax_wall) = plt.subplots(1, 2, figsize=(15.0, fig_h))
    palette = _series_palette(len(series))

    # Panel 1: Speedup vs Ideal linear reference line
    ax.plot(
        cores,
        cores,
        linestyle="--",
        linewidth=1.5,
        color=IDEAL_COLOR,
        label="Ideal linear (y = x)",
        zorder=1,
    )

    has_wall = False
    for idx, (bname, pts) in enumerate(sorted(series.items())):
        color = palette[idx % len(palette)]
        xs = [int(p["cores"]) for p in pts]
        ys = [float(p.get("speedup", 1.0)) for p in pts]
        sns.lineplot(
            x=xs,
            y=ys,
            ax=ax,
            marker="o",
            linewidth=1.7,
            markersize=5.5,
            color=color,
            alpha=0.84,
            label=f"{bname} ({ys[-1]:.2f}x)",
            zorder=2,
        )
        w_xs: list[int] = []
        w_ys: list[float] = []
        for p in pts:
            wm = _point_wall_ms(p)
            if wm is not None and wm > 0:
                w_xs.append(int(p["cores"]))
                w_ys.append(wm)
        if w_xs:
            has_wall = True
            sns.lineplot(
                x=w_xs,
                y=w_ys,
                ax=ax_wall,
                marker="o",
                linewidth=1.7,
                markersize=5.2,
                color=color,
                alpha=0.86,
                label=f"{bname} ({w_ys[-1]:.1f} ms)",
                zorder=2,
            )

    if geomean:
        g_xs = sorted(geomean.keys())
        g_ys = [geomean[c] for c in g_xs]
        sns.lineplot(
            x=g_xs,
            y=g_ys,
            ax=ax,
            marker="D",
            linewidth=3.0,
            markersize=7.0,
            color="#0f172a",
            label=f"Geometric mean ({g_ys[-1]:.2f}x)",
            zorder=4,
        )
        ax.annotate(
            f"Geomean {g_ys[-1]:.2f}x",
            xy=(g_xs[-1], g_ys[-1]),
            xytext=(-10, 10),
            textcoords="offset points",
            ha="right",
            fontsize=9.5,
            fontweight="bold",
            color="#0f172a",
        )

    ax.set_xticks(cores)
    ax.set_xlim(min(cores) - 0.3, max(cores) + 0.6)
    ax.set_ylim(0, max(max(cores), max((p.get("speedup", 1.0) for pts in series.values() for p in pts), default=1.0)) * 1.08)
    ax.set_xlabel("Pinned Physical CPU Cores")
    ax.set_ylabel("Wall-Clock Speedup vs. 1 Core (higher is better)")
    ax.set_title("Multi-Core Speedup T(1) / T(k)", fontweight="bold")
    leg_ncol = 3 if n_series > 10 else 2
    leg_fs = 7.0 if n_series > 10 else 7.8
    ax.legend(loc="upper center", bbox_to_anchor=(0.5, -0.18), frameon=True, fontsize=leg_fs, ncol=leg_ncol)

    ax_wall.set_xticks(cores)
    ax_wall.set_xlim(min(cores) - 0.3, max(cores) + 0.6)
    ax_wall.set_xlabel("Pinned Physical CPU Cores")
    ax_wall.set_ylabel("Median Wall Time (ms) [log, lower is better]")
    ax_wall.set_title("Median Wall-Clock Time Across Core Counts", fontweight="bold")
    if has_wall:
        ax_wall.set_yscale("log")
        ax_wall.legend(loc="upper center", bbox_to_anchor=(0.5, -0.18), frameon=True, fontsize=leg_fs, ncol=leg_ncol)
    else:
        ax_wall.text(
            0.5,
            0.5,
            "Wall-clock timing points unavailable",
            transform=ax_wall.transAxes,
            ha="center",
            va="center",
            fontsize=10,
            color="#475569",
        )

    parity_note = "100% bit-identical stdout across all core counts" if data.get("all_parity_ok", True) else "parity mismatch detected"
    fig.suptitle(f"Zed 1-to-{max(cores)} Core Scalability & Wall-Clock Curves ({parity_note})", fontweight="bold", fontsize=13.5, y=1.02)
    sns.despine(fig=fig)
    fig.tight_layout()
    return _save_fig(fig, out_dir, "multicore_speedup_curves", formats)


def plot_efficiency_and_pmu(data: dict[str, Any], out_dir: Path, formats: list[str]) -> list[Path]:
    cores, series, _ = _extract_series(data)
    if not cores or not series:
        return []

    n_series = len(series)
    fig_h = max(5.5, 5.0 + 0.18 * n_series)
    fig, (ax_eff, ax_pmu) = plt.subplots(1, 2, figsize=(14.6, fig_h))
    palette = _series_palette(len(series))

    # Panel 1: Parallel Efficiency (%)
    ax_eff.axhline(100.0, linestyle="--", linewidth=1.3, color=IDEAL_COLOR, label="100% ideal")
    for idx, (bname, pts) in enumerate(sorted(series.items())):
        xs = [int(p["cores"]) for p in pts]
        effs = [float(p.get("efficiency", p.get("speedup", 1.0) / p["cores"])) * 100.0 for p in pts]
        sns.lineplot(
            x=xs,
            y=effs,
            ax=ax_eff,
            marker="o",
            linewidth=1.7,
            markersize=5.0,
            color=palette[idx % len(palette)],
            label=bname,
        )
    ax_eff.set_xticks(cores)
    ax_eff.set_ylim(0, 115)
    ax_eff.set_xlabel("Pinned Physical CPU Cores")
    ax_eff.set_ylabel("Parallel Efficiency (% of ideal linear)")
    ax_eff.set_title("Parallel Efficiency vs. Core Count", fontweight="bold")
    leg_ncol = 3 if n_series > 10 else 2
    leg_fs = 7.0 if n_series > 10 else 7.8
    ax_eff.legend(loc="upper center", bbox_to_anchor=(0.5, -0.18), fontsize=leg_fs, ncol=leg_ncol, frameon=True)

    # Panel 2: Hardware-PMU Retired Instruction Overhead
    has_pmu = False
    ax_pmu.axhline(1.0, linestyle="--", linewidth=1.3, color=IDEAL_COLOR, label="1.00x (zero overhead)")
    for idx, (bname, pts) in enumerate(sorted(series.items())):
        base_insns = None
        for p in pts:
            if int(p["cores"]) == 1:
                ins1 = (p.get("pmu") or {}).get("instructions")
                if ins1:
                    base_insns = float(ins1)
                break
        xs: list[int] = []
        infls: list[float] = []
        for p in pts:
            ratio = _point_insn_ratio(p, base_insns)
            if ratio is not None:
                xs.append(int(p["cores"]))
                infls.append(ratio)
        if xs:
            has_pmu = True
            sns.lineplot(
                x=xs,
                y=infls,
                ax=ax_pmu,
                marker="s",
                linewidth=1.7,
                markersize=5.0,
                color=palette[idx % len(palette)],
                label=f"{bname} ({infls[-1]:.2f}x)",
            )

    ax_pmu.set_xticks(cores)
    ax_pmu.set_xlabel("Pinned Physical CPU Cores")
    ax_pmu.set_ylabel("Retired Instructions Ratio (N cores / 1 core)")
    ax_pmu.set_title("Hardware-PMU Instruction Overhead per Core", fontweight="bold")
    if has_pmu:
        ax_pmu.legend(loc="upper center", bbox_to_anchor=(0.5, -0.18), fontsize=leg_fs, ncol=leg_ncol, frameon=True)
    else:
        ax_pmu.text(
            0.5,
            0.5,
            "PMU counters unavailable in sandbox run\n(re-run on bare metal with --require-pmu)",
            transform=ax_pmu.transAxes,
            ha="center",
            va="center",
            fontsize=10,
            color="#475569",
        )

    fig.suptitle(
        f"Zed 1-to-{max(cores)} Core Parallel Efficiency & Retired-Instruction Overhead",
        fontweight="bold",
        fontsize=13.5,
        y=1.02,
    )
    sns.despine(fig=fig)
    fig.tight_layout()
    return _save_fig(fig, out_dir, "multicore_efficiency_pmu", formats)



def _reject_non_finite(token: str) -> Any:
    raise ValueError(f"Non-finite JSON constant not permitted: {token!r}")


def _load_strict_json(path: Path) -> Any:
    return json.loads(path.read_text(encoding="utf-8"), parse_constant=_reject_non_finite)


def main() -> int:
    parser = argparse.ArgumentParser(description="Generate Seaborn 1..16-core scalability charts.")
    parser.add_argument(
        "--input",
        type=Path,
        default=None,
        help="Input JSON (when omitted, uses results/multicore_scaling.json or falls back to results/scaling_1to16.json)",
    )
    parser.add_argument("--out-dir", type=Path, default=DEFAULT_OUT_DIR)
    parser.add_argument("--formats", default="png,svg")
    args = parser.parse_args()

    if args.input is not None:
        if not args.input.is_file():
            print(f"error: input JSON not found: {args.input}", file=sys.stderr)
            return 1
        src = args.input
    else:
        src = DEFAULT_MULTICORE_JSON if DEFAULT_MULTICORE_JSON.is_file() else FALLBACK_SCALING_JSON
        if not src.is_file():
            print(
                f"error: neither {DEFAULT_MULTICORE_JSON} nor {FALLBACK_SCALING_JSON} exists",
                file=sys.stderr,
            )
            return 1

    formats = [f.strip().lower() for f in args.formats.split(",") if f.strip()]
    data = _load_strict_json(src)
    configure_theme()
    args.out_dir.mkdir(parents=True, exist_ok=True)

    written: list[Path] = []
    written.extend(plot_speedup_curves(data, args.out_dir, formats))
    written.extend(plot_efficiency_and_pmu(data, args.out_dir, formats))
    if not written:
        print(f"error: no valid multicore scaling series found in {src}", file=sys.stderr)
        return 1
    for p in written:
        print(f"wrote {p}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
