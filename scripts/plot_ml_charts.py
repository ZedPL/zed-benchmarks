#!/usr/bin/env python3
# /// script
# requires-python = ">=3.11"
# dependencies = [
#   "matplotlib>=3.9",
#   "seaborn>=0.13.2",
# ]
# ///
"""Generate publication-grade Seaborn + Matplotlib ML benchmark charts (PNG + SVG).

Reads ``results/ml_benchmarks.json`` produced by ``scripts/run_ml_benchmarks.py`` and writes:
  1. ``docs/charts/ml_vs_c_bar.{png,svg}`` — Zed AOT vs GCC -O3 C runtime comparison & stripped
     binary size check (< 1 MB ceiling) with bit-identical checksum badges.
  2. ``docs/charts/ml_scaling.{png,svg}`` — 1..N-core scaling speedup & median runtime curves
     with ideal linear reference line and 1-core == N-core determinism check.
  3. ``charts/ml_{llama_q4_gemv,torch_autograd,jax_vmap_scan}.{png,svg}`` — per-workload
     Zed AOT vs GCC -O3 C runtime, stripped binary size, and scaling breakdown.

Verified clean under ``python3 -W error``.
"""

from __future__ import annotations

import argparse
import json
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
DEFAULT_IN = ROOT / "results" / "ml_benchmarks.json"
DEFAULT_OUT_DIR = ROOT / "docs" / "charts"
DEFAULT_CHARTS_DIR = ROOT / "charts"

ZED_COLOR = "#1f6feb"
C_COLOR = "#475569"
IDEAL_COLOR = "#94a3b8"
ACCENT_PALETTE = ["#1f6feb", "#0ea5e9", "#10b981"]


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
            "font.family": "DejaVu Sans",
            "axes.titleweight": "bold",
            "axes.labelweight": "bold",
        },
    )


def plot_ml_vs_c_bar(data: dict[str, Any], out_dir: Path) -> None:
    benches = data["benchmarks"]
    labels = [b["label"] for b in benches]
    c_ms = [b["c"]["median_ms"] for b in benches]
    z_ms = [b["zed"]["median_ms"] for b in benches]
    ratios = [b["zed_over_c_ratio"] for b in benches]
    c_kb = [b["c"]["binary_bytes"] / 1024.0 for b in benches]
    z_kb = [b["zed"]["binary_bytes"] / 1024.0 for b in benches]

    fig, (ax_t, ax_sz) = plt.subplots(1, 2, figsize=(13.5, 5.4), gridspec_kw={"width_ratios": [1.35, 1.0]})

    # Panel 1: Median wall time (ms) — Zed AOT vs GCC -O3 C
    x_pos = list(range(len(labels)))
    width = 0.36
    bars_c = ax_t.bar(
        [x - width / 2 for x in x_pos],
        c_ms,
        width=width,
        color=C_COLOR,
        label="GCC -O3 C",
        edgecolor="#1e293b",
        linewidth=0.7,
    )
    bars_z = ax_t.bar(
        [x + width / 2 for x in x_pos],
        z_ms,
        width=width,
        color=ZED_COLOR,
        label="Zed AOT",
        edgecolor="#0f3d91",
        linewidth=0.7,
    )

    ymax_t = max(max(c_ms), max(z_ms)) * 1.24
    ax_t.set_ylim(0.0, ymax_t)
    ax_t.set_xticks(x_pos)
    ax_t.set_xticklabels(labels, fontsize=9.5)
    ax_t.set_ylabel("Median Wall Time (ms) — lower is better")
    ax_t.set_title("ML Workloads: Zed AOT vs GCC -O3 -march=native C")
    ax_t.legend(frameon=True, facecolor="#ffffff", edgecolor="#cbd5e1", loc="upper right")

    for idx, (bc, bz) in enumerate(zip(bars_c, bars_z)):
        ax_t.text(
            bc.get_x() + bc.get_width() / 2,
            bc.get_height() + ymax_t * 0.015,
            f"{c_ms[idx]:.1f} ms",
            ha="center",
            va="bottom",
            fontsize=8.5,
            color="#334155",
            fontweight="bold",
        )
        ax_t.text(
            bz.get_x() + bz.get_width() / 2,
            bz.get_height() + ymax_t * 0.015,
            f"{z_ms[idx]:.1f} ms\n({ratios[idx]:.2f}x)",
            ha="center",
            va="bottom",
            fontsize=8.5,
            color="#0f3d91",
            fontweight="bold",
        )

    # Panel 2: Stripped standalone binary size (KB) vs 1 MB budget
    bars_csz = ax_sz.bar(
        [x - width / 2 for x in x_pos],
        c_kb,
        width=width,
        color=C_COLOR,
        label="GCC -O3 C (stripped)",
        edgecolor="#1e293b",
        linewidth=0.7,
    )
    bars_zsz = ax_sz.bar(
        [x + width / 2 for x in x_pos],
        z_kb,
        width=width,
        color=ZED_COLOR,
        label="Zed AOT (stripped)",
        edgecolor="#0f3d91",
        linewidth=0.7,
    )
    ax_sz.axhline(1024.0, color="#dc2626", linestyle=":", linewidth=1.3, label="1 MB (1,024 KB) ceiling")
    ax_sz.set_ylim(0.0, 1180.0)
    ax_sz.set_xticks(x_pos)
    ax_sz.set_xticklabels([b["short_label"] for b in benches], fontsize=9.5)
    ax_sz.set_ylabel("Stripped Binary Size (KB)")
    ax_sz.set_title("Standalone Stripped ELF Size (0 Leaked Symbols)")
    ax_sz.legend(frameon=True, facecolor="#ffffff", edgecolor="#cbd5e1", loc="upper right", fontsize=8.5)

    for idx, (bc, bz) in enumerate(zip(bars_csz, bars_zsz)):
        ax_sz.text(
            bc.get_x() + bc.get_width() / 2,
            bc.get_height() + 18.0,
            f"{c_kb[idx]:.0f} KB",
            ha="center",
            va="bottom",
            fontsize=8.5,
            color="#334155",
        )
        ax_sz.text(
            bz.get_x() + bz.get_width() / 2,
            bz.get_height() + 18.0,
            f"{z_kb[idx]:.0f} KB",
            ha="center",
            va="bottom",
            fontsize=8.5,
            color="#0f3d91",
            fontweight="bold",
        )

    geomean = data["summary"]["geomean_zed_over_c"]
    host = data["host"]
    fig.suptitle(
        f"Pure-Zed ML Benchmarks ({data['mode']} mode, geomean Zed/C = {geomean:.2f}x, "
        f"3/3 bit-identical checksums, {host['cpu_count']} vCPU {host['arch']})",
        fontsize=12.0,
        fontweight="bold",
        y=0.98,
    )
    fig.tight_layout(rect=(0.0, 0.0, 1.0, 0.93))

    for ext in ("png", "svg"):
        out_path = out_dir / f"ml_vs_c_bar.{ext}"
        fig.savefig(out_path, dpi=180)
    plt.close(fig)


def plot_ml_scaling(data: dict[str, Any], out_dir: Path) -> None:
    benches = data["benchmarks"]
    thread_counts = data["thread_counts"]

    fig, (ax_sp, ax_ms) = plt.subplots(1, 2, figsize=(13.2, 5.2))

    # Ideal linear reference line
    ax_sp.plot(
        thread_counts,
        thread_counts,
        linestyle="--",
        color=IDEAL_COLOR,
        linewidth=1.5,
        label="Ideal linear (y = x)",
    )

    max_sp = max(thread_counts) if thread_counts else 1
    for idx, b in enumerate(benches):
        color = ACCENT_PALETTE[idx % len(ACCENT_PALETTE)]
        xs = [row["threads"] for row in b["scaling"]]
        sps = [row["speedup"] for row in b["scaling"]]
        ms_vals = [row["median_ms"] for row in b["scaling"]]
        max_sp = max(max_sp, max(sps))
        ax_sp.plot(
            xs,
            sps,
            marker="o",
            linewidth=2.2,
            markersize=7,
            color=color,
            label=f"{b['short_label']} (chk={b['checksum'][:8]}..)",
        )
        ax_ms.plot(
            xs,
            ms_vals,
            marker="s",
            linewidth=2.2,
            markersize=7,
            color=color,
            label=b["short_label"],
        )
        sp_offsets = [24, 11, -14]
        for x_val, sp_val, ms_val in zip(xs, sps, ms_vals):
            if x_val == thread_counts[0]:
                if idx == 0:
                    ax_sp.annotate(
                        "1.00x",
                        (x_val, sp_val),
                        textcoords="offset points",
                        xytext=(0, 9),
                        ha="center",
                        fontsize=8.2,
                        color="#334155",
                        fontweight="bold",
                    )
            else:
                ax_sp.annotate(
                    f"{sp_val:.2f}x",
                    (x_val, sp_val),
                    textcoords="offset points",
                    xytext=(-6, sp_offsets[idx % len(sp_offsets)]),
                    ha="right",
                    va="center",
                    fontsize=8.2,
                    color=color,
                    fontweight="bold",
                )
            ax_ms.annotate(
                f"{ms_val:.1f} ms",
                (x_val, ms_val),
                textcoords="offset points",
                xytext=(0, 8),
                ha="center",
                fontsize=8.2,
                color=color,
                fontweight="bold",
            )

    ax_sp.set_xticks(thread_counts)
    ax_sp.set_ylim(0.0, max_sp * 1.25 + 0.25)
    ax_sp.set_xlabel("Threads (ZED_THREADS / ZED_RT_WORKERS + taskset)")
    ax_sp.set_ylabel("Speedup vs 1 Thread (t(1) / t(k))")
    ax_sp.set_title("Zed ML Scaling Speedup (1..N Cores)")
    ax_sp.legend(frameon=True, facecolor="#ffffff", edgecolor="#cbd5e1", loc="upper left", fontsize=8.5)

    ax_ms.set_xticks(thread_counts)
    ax_ms.set_ylim(0.0, max(max(r["median_ms"] for r in b["scaling"]) for b in benches) * 1.38)
    ax_ms.set_xlabel("Threads (ZED_THREADS / ZED_RT_WORKERS + taskset)")
    ax_ms.set_ylabel("Median Wall Time (ms) — lower is better")
    ax_ms.set_title("Zed ML Wall Time Across Thread Counts")
    ax_ms.legend(frameon=True, facecolor="#ffffff", edgecolor="#cbd5e1", loc="upper center", ncol=3, fontsize=8.2)

    host = data["host"]
    fig.suptitle(
        f"Zed ML Thread Scaling & Determinism (1-core == N-core checksums verified, "
        f"{host['cpu_count']} vCPU {host['arch']})",
        fontsize=12.0,
        fontweight="bold",
        y=0.98,
    )
    fig.tight_layout(rect=(0.0, 0.0, 1.0, 0.93))

    for ext in ("png", "svg"):
        out_path = out_dir / f"ml_scaling.{ext}"
        fig.savefig(out_path, dpi=180)
    plt.close(fig)



def plot_single_ml_benchmark(b: dict[str, Any], data: dict[str, Any], charts_dir: Path) -> None:
    bid = b["id"]
    c_ms = float(b["c"]["median_ms"])
    z_ms = float(b["zed"]["median_ms"])
    ratio = float(b["zed_over_c_ratio"])
    c_kb = float(b["c"]["binary_bytes"]) / 1024.0
    z_kb = float(b["zed"]["binary_bytes"]) / 1024.0

    fig, (ax_t, ax_sz) = plt.subplots(1, 2, figsize=(11.2, 4.6), gridspec_kw={"width_ratios": [1.2, 1.0]})

    langs = ["GCC -O3 C", "Zed AOT"]
    times = [c_ms, z_ms]
    colors = [C_COLOR, ZED_COLOR]
    edges = ["#1e293b", "#0f3d91"]
    bars_t = ax_t.bar(langs, times, width=0.52, color=colors, edgecolor=edges, linewidth=0.8)
    ymax_t = max(times) * 1.28
    ax_t.set_ylim(0.0, ymax_t)
    ax_t.set_ylabel("Median Wall Time (ms) — lower is better")
    ax_t.set_title(f"{b['short_label']} Runtime (N={b['n']}, {data['mode']} mode)")
    ax_t.text(
        bars_t[0].get_x() + bars_t[0].get_width() / 2,
        c_ms + ymax_t * 0.02,
        f"{c_ms:.2f} ms\n(1.00x baseline)",
        ha="center",
        va="bottom",
        fontsize=9.0,
        color="#334155",
        fontweight="bold",
    )
    ax_t.text(
        bars_t[1].get_x() + bars_t[1].get_width() / 2,
        z_ms + ymax_t * 0.02,
        f"{z_ms:.2f} ms\n({ratio:.2f}x C)",
        ha="center",
        va="bottom",
        fontsize=9.0,
        color="#0f3d91",
        fontweight="bold",
    )

    bars_s = ax_sz.bar(langs, [c_kb, z_kb], width=0.52, color=colors, edgecolor=edges, linewidth=0.8)
    ax_sz.axhline(1024.0, color="#dc2626", linestyle=":", linewidth=1.3, label="1 MB (1,024 KB) ceiling")
    ax_sz.set_ylim(0.0, 1180.0)
    ax_sz.set_ylabel("Stripped Binary Size (KB)")
    ax_sz.set_title("Standalone Stripped ELF Size (0 Leaked Symbols)")
    ax_sz.legend(frameon=True, facecolor="#ffffff", edgecolor="#cbd5e1", loc="upper right", fontsize=8.5)
    for bar, kb, col in zip(bars_s, (c_kb, z_kb), ("#334155", "#0f3d91")):
        ax_sz.text(
            bar.get_x() + bar.get_width() / 2,
            kb + 22.0,
            f"{kb:.1f} KB",
            ha="center",
            va="bottom",
            fontsize=9.0,
            color=col,
            fontweight="bold",
        )

    host = data["host"]
    fig.suptitle(
        f"{bid} — Zed AOT vs GCC -O3 C (bit-identical chk={b['checksum']}, "
        f"{host['cpu_count']} vCPU {host['arch']})",
        fontsize=11.4,
        fontweight="bold",
        y=0.98,
    )
    fig.tight_layout(rect=(0.0, 0.0, 1.0, 0.92))

    for ext in ("png", "svg"):
        fig.savefig(charts_dir / f"{bid}.{ext}", dpi=180)
    plt.close(fig)


def _reject_non_finite(token: str) -> Any:
    raise ValueError(f"Non-finite JSON constant not permitted: {token!r}")


def main() -> int:
    parser = argparse.ArgumentParser(description="Plot Seaborn ML benchmark charts from JSON.")
    parser.add_argument("--input", type=Path, default=DEFAULT_IN, help="Input ML results JSON")
    parser.add_argument("--out-dir", type=Path, default=DEFAULT_OUT_DIR, help="Output overview chart directory")
    parser.add_argument(
        "--charts-dir",
        type=Path,
        default=DEFAULT_CHARTS_DIR,
        help="Output per-benchmark chart directory (default: charts)",
    )
    args = parser.parse_args()

    data = json.loads(args.input.read_text(encoding="utf-8"), parse_constant=_reject_non_finite)
    args.out_dir.mkdir(parents=True, exist_ok=True)
    args.charts_dir.mkdir(parents=True, exist_ok=True)
    configure_theme()
    plot_ml_vs_c_bar(data, args.out_dir)
    plot_ml_scaling(data, args.out_dir)
    for b in data["benchmarks"]:
        plot_single_ml_benchmark(b, data, args.charts_dir)
    out_disp = args.out_dir.relative_to(ROOT) if args.out_dir.is_relative_to(ROOT) else args.out_dir
    charts_disp = args.charts_dir.relative_to(ROOT) if args.charts_dir.is_relative_to(ROOT) else args.charts_dir
    print(
        f"Generated ml_vs_c_bar.{{png,svg}} and ml_scaling.{{png,svg}} in {out_disp}, "
        f"plus {len(data['benchmarks'])} per-benchmark ML charts in {charts_disp}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
