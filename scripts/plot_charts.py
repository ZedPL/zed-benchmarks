#!/usr/bin/env python3
# /// script
# requires-python = ">=3.10"
# dependencies = [
#   "matplotlib>=3.8",
#   "pandas>=2.1",
#   "seaborn>=0.13",
# ]
# ///
"""Generate publication-grade Seaborn comparison charts for zed-benchmarks.

Reads `results/bench_full.json` (and optionally `results/scaling_1to16.json`)
and writes crisp high-DPI PNG charts under `charts/`:
  - `charts/overview_vs_c.png` : Relative wall time & retired instructions vs. C across all benchmarks
  - `charts/binary_size.png`   : Stripped standalone binary size (KiB) across native languages
  - `charts/<bench>.png`       : Per-benchmark 3-panel comparison (Wall Time, Retired Instructions, Peak RSS)
  - `charts/scaling_1to16.png` : 1-to-16 core Zed hardware-PMU speedup & efficiency curves (when present)

Run standalone:
  uv run scripts/plot_charts.py --bench-json results/bench_full.json --out-dir charts
"""

from __future__ import annotations

import argparse
import json
import math
import sys
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import matplotlib.ticker as ticker
import pandas as pd
import seaborn as sns

LANG_ORDER = ["zed", "c", "cpp", "rust", "go", "java", "julia", "python"]
LANG_LABELS = {
    "zed": "Zed",
    "c": "C (GCC -O3)",
    "cpp": "C++ (G++ -O3)",
    "rust": "Rust",
    "go": "Go",
    "java": "Java",
    "julia": "Julia",
    "python": "Python",
}
LANG_PALETTE = {
    "zed": "#4F46E5",     # Vivid indigo highlight for Zed
    "c": "#0F766E",       # Deep teal for C baseline
    "cpp": "#0D9488",     # Teal
    "rust": "#EA580C",    # Rust orange
    "go": "#0284C7",      # Go sky blue
    "java": "#B45309",    # Amber
    "julia": "#7C3AED",   # Violet
    "python": "#64748B",  # Slate gray
}


def configure_theme() -> None:
    sns.set_theme(
        style="whitegrid",
        context="notebook",
        rc={
            "axes.edgecolor": "#CBD5E1",
            "axes.linewidth": 0.9,
            "grid.color": "#E2E8F0",
            "grid.linestyle": "--",
            "grid.linewidth": 0.7,
            "font.sans-serif": ["DejaVu Sans", "Inter", "Arial", "sans-serif"],
            "axes.titleweight": "bold",
            "axes.labelweight": "bold",
            "figure.facecolor": "#FFFFFF",
            "axes.facecolor": "#FAFBFC",
        },
    )


def ordered_langs(lang_map: dict) -> list[str]:
    known = [l for l in LANG_ORDER if l in lang_map]
    extra = [l for l in lang_map if l not in known]
    return known + extra


def fmt_metric_val(val: float, unit: str) -> str:
    if unit == "ms":
        if val >= 1000:
            return f"{val / 1000.0:.2f} s"
        if val >= 100:
            return f"{val:.0f} ms"
        return f"{val:.1f} ms"
    if unit == "B_insns":
        if val >= 100:
            return f"{val:.0f}B"
        if val >= 10:
            return f"{val:.1f}B"
        if val >= 1:
            return f"{val:.2f}B"
        return f"{val * 1000:.0f}M"
    if unit == "MiB":
        if val >= 100:
            return f"{val:.0f} MiB"
        return f"{val:.1f} MiB"
    if unit == "KiB":
        if val >= 1024:
            return f"{val / 1024.0:.2f} MiB"
        return f"{val:.1f} KiB"
    return f"{val:.2f}x"


def plot_single_benchmark(bench: str, bdata: dict, out_path: Path) -> None:
    lang_map = bdata.get("languages", {})
    langs = ordered_langs(lang_map)
    if not langs:
        return

    rows = []
    for lang in langs:
        entry = lang_map[lang]
        cold = entry.get("cold") or {}
        warm = entry.get("warm") or {}
        pmu = entry.get("pmu") or {}
        rss_kib = entry.get("peak_rss_kib")
        rows.append(
            {
                "lang_key": lang,
                "lang": LANG_LABELS.get(lang, lang),
                "cold_ms": float(cold.get("median_ms", 0.0)),
                "iqr_ms": float(cold.get("iqr_ms", 0.0)),
                "warm_ms": float(warm["median_ms"]) if warm and "median_ms" in warm else None,
                "insns_b": float(pmu["instructions"]) / 1e9 if "instructions" in pmu else None,
                "rss_mib": float(rss_kib) / 1024.0 if rss_kib is not None else None,
            }
        )
    df = pd.DataFrame(rows)
    palette = {LANG_LABELS.get(k, k): LANG_PALETTE.get(k, "#475569") for k in langs}

    fig, axes = plt.subplots(1, 3, figsize=(15.5, 4.8), sharey=True)
    n_val = bdata.get("n", 0)
    domain = bdata.get("domain", "")
    fig.suptitle(
        f"{bench}  (N = {n_val:,}  •  domain: {domain})",
        fontsize=14,
        fontweight="bold",
        y=0.98,
        color="#0F172A",
    )

    # Panel 1: Cold Wall Time (ms) + optional warm-JIT diamond marker
    ax = axes[0]
    positive_wall = [v for v in df["cold_ms"] if v > 0]
    use_log_wall = bool(positive_wall) and (max(positive_wall) / max(min(positive_wall), 1e-6) > 8.0)
    sns.barplot(
        data=df,
        y="lang",
        x="cold_ms",
        hue="lang",
        palette=palette,
        legend=False,
        ax=ax,
        edgecolor="#0F172A",
        linewidth=0.6,
        alpha=0.92,
    )
    if use_log_wall:
        ax.set_xscale("log")
    for idx, row in df.iterrows():
        val = row["cold_ms"]
        if val <= 0:
            continue
        is_zed = row["lang_key"] == "zed"
        if is_zed:
            ax.patches[idx].set_linewidth(1.8)
        x_pos = val * 1.12 if use_log_wall else val + max(positive_wall) * 0.02
        label = fmt_metric_val(val, "ms")
        if row["warm_ms"] is not None and not pd.isna(row["warm_ms"]):
            ax.scatter(
                [row["warm_ms"]],
                [idx],
                marker="D",
                s=36,
                color="#FACC15",
                edgecolor="#0F172A",
                zorder=5,
                label="Warm JIT" if idx == df["warm_ms"].first_valid_index() else None,
            )
            label += f" (warm {fmt_metric_val(row['warm_ms'], 'ms')})"
        ax.text(
            x_pos,
            idx,
            label,
            va="center",
            ha="left",
            fontsize=8.5,
            fontweight="bold" if is_zed else "normal",
            color="#312E81" if is_zed else "#1E293B",
        )
    if use_log_wall:
        ax.set_xlim(right=max(positive_wall) * 14.0)
    else:
        ax.set_xlim(right=max(positive_wall) * 1.48 if positive_wall else 1.0)
    ax.set_title("Wall Time (lower is better)", fontsize=11, pad=8)
    ax.set_xlabel("Median wall time (ms)" + (" [log]" if use_log_wall else ""))
    ax.set_ylabel("")
    if df["warm_ms"].notna().any():
        ax.legend(loc="upper right", frameon=True, fontsize=8)

    # Panel 2: Retired Instructions (Hardware PMU, billions)
    ax = axes[1]
    insns_df = df.dropna(subset=["insns_b"])
    if not insns_df.empty:
        pos_i = [v for v in insns_df["insns_b"] if v > 0]
        use_log_i = bool(pos_i) and (max(pos_i) / max(min(pos_i), 1e-6) > 8.0)
        sns.barplot(
            data=df,
            y="lang",
            x="insns_b",
            hue="lang",
            palette=palette,
            legend=False,
            ax=ax,
            edgecolor="#0F172A",
            linewidth=0.6,
            alpha=0.92,
        )
        if use_log_i:
            ax.set_xscale("log")
        for idx, row in df.iterrows():
            val = row["insns_b"]
            if val is None or pd.isna(val) or val <= 0:
                continue
            is_zed = row["lang_key"] == "zed"
            if is_zed:
                ax.patches[idx].set_linewidth(1.8)
            x_pos = val * 1.12 if use_log_i else val + max(pos_i) * 0.02
            ax.text(
                x_pos,
                idx,
                fmt_metric_val(val, "B_insns"),
                va="center",
                ha="left",
                fontsize=8.5,
                fontweight="bold" if is_zed else "normal",
                color="#312E81" if is_zed else "#1E293B",
            )
        if use_log_i:
            ax.set_xlim(right=max(pos_i) * 5.0)
        else:
            ax.set_xlim(right=max(pos_i) * 1.32 if pos_i else 1.0)
        ax.set_title("Retired Instructions (PMU, lower is better)", fontsize=11, pad=8)
        ax.set_xlabel("Billions of instructions" + (" [log]" if use_log_i else ""))
    else:
        ax.text(0.5, 0.5, "PMU unavailable", ha="center", va="center", transform=ax.transAxes)
        ax.set_title("Retired Instructions", fontsize=11, pad=8)
    ax.set_ylabel("")

    # Panel 3: Peak RSS (MiB)
    ax = axes[2]
    rss_df = df.dropna(subset=["rss_mib"])
    if not rss_df.empty:
        pos_r = [v for v in rss_df["rss_mib"] if v > 0]
        use_log_r = bool(pos_r) and (max(pos_r) / max(min(pos_r), 1e-6) > 10.0)
        sns.barplot(
            data=df,
            y="lang",
            x="rss_mib",
            hue="lang",
            palette=palette,
            legend=False,
            ax=ax,
            edgecolor="#0F172A",
            linewidth=0.6,
            alpha=0.92,
        )
        if use_log_r:
            ax.set_xscale("log")
        for idx, row in df.iterrows():
            val = row["rss_mib"]
            if val is None or pd.isna(val) or val <= 0:
                continue
            is_zed = row["lang_key"] == "zed"
            if is_zed:
                ax.patches[idx].set_linewidth(1.8)
            x_pos = val * 1.12 if use_log_r else val + max(pos_r) * 0.02
            ax.text(
                x_pos,
                idx,
                fmt_metric_val(val, "MiB"),
                va="center",
                ha="left",
                fontsize=8.5,
                fontweight="bold" if is_zed else "normal",
                color="#312E81" if is_zed else "#1E293B",
            )
        if use_log_r:
            ax.set_xlim(right=max(pos_r) * 5.0)
        else:
            ax.set_xlim(right=max(pos_r) * 1.32 if pos_r else 1.0)
        ax.set_title("Peak Memory RSS (lower is better)", fontsize=11, pad=8)
        ax.set_xlabel("Peak RSS (MiB)" + (" [log]" if use_log_r else ""))
    else:
        ax.text(0.5, 0.5, "RSS unavailable", ha="center", va="center", transform=ax.transAxes)
        ax.set_title("Peak Memory RSS", fontsize=11, pad=8)
    ax.set_ylabel("")

    sns.despine(fig=fig, left=False, bottom=False)
    fig.tight_layout(rect=[0, 0, 1, 0.93])
    out_path.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(out_path, dpi=160, bbox_inches="tight")
    plt.close(fig)


def plot_overview_vs_c(report: dict, out_path: Path) -> None:
    rows = []
    for bench, bdata in report.get("results", {}).items():
        lmap = bdata.get("languages", {})
        c_entry = lmap.get("c")
        if not c_entry:
            continue
        c_ms = float((c_entry.get("cold") or {}).get("median_ms", 0.0))
        c_insns = float((c_entry.get("pmu") or {}).get("instructions", 0) or 0)
        if c_ms <= 0:
            continue
        for lang in ordered_langs(lmap):
            if lang == "c":
                continue
            entry = lmap[lang]
            ms = float((entry.get("cold") or {}).get("median_ms", 0.0))
            if ms <= 0:
                continue
            insns = float((entry.get("pmu") or {}).get("instructions", 0) or 0)
            rows.append(
                {
                    "benchmark": bench,
                    "lang_key": lang,
                    "language": LANG_LABELS.get(lang, lang),
                    "wall_ratio_vs_c": ms / c_ms,
                    "insn_ratio_vs_c": (insns / c_insns) if (c_insns > 0 and insns > 0) else None,
                }
            )
    if not rows:
        return

    df = pd.DataFrame(rows)
    langs_present = [l for l in LANG_ORDER if l != "c" and l in set(df["lang_key"])]
    hue_order = [LANG_LABELS.get(l, l) for l in langs_present]
    palette = {LANG_LABELS.get(l, l): LANG_PALETTE.get(l, "#475569") for l in langs_present}

    fig, (ax1, ax2) = plt.subplots(2, 1, figsize=(13.5, 9.2), sharex=True)
    fig.suptitle(
        "Cross-Language Overview Relative to GCC -O3 C  (1.0x = C Parity, Lower is Better)",
        fontsize=14,
        fontweight="bold",
        y=0.985,
        color="#0F172A",
    )

    sns.barplot(
        data=df,
        x="benchmark",
        y="wall_ratio_vs_c",
        hue="language",
        hue_order=hue_order,
        palette=palette,
        ax=ax1,
        edgecolor="#0F172A",
        linewidth=0.45,
        alpha=0.93,
    )
    ax1.axhline(1.0, color="#0F766E", linestyle="--", linewidth=1.4, label="C (GCC -O3) = 1.0x")
    ax1.set_yscale("log")
    ax1.yaxis.set_major_formatter(ticker.FuncFormatter(lambda y, _: f"{y:g}x"))
    ax1.set_ylabel("Wall Time / C Wall Time [log]")
    ax1.set_xlabel("")
    ax1.set_title("Cold Wall-Clock Ratio vs. C", fontsize=11.5, pad=6)
    ax1.legend(
        loc="upper left",
        bbox_to_anchor=(1.01, 1.0),
        borderaxespad=0,
        frameon=True,
        title="Language",
    )

    idf = df.dropna(subset=["insn_ratio_vs_c"])
    if not idf.empty:
        sns.barplot(
            data=idf,
            x="benchmark",
            y="insn_ratio_vs_c",
            hue="language",
            hue_order=hue_order,
            palette=palette,
            ax=ax2,
            edgecolor="#0F172A",
            linewidth=0.45,
            alpha=0.93,
            legend=False,
        )
        ax2.axhline(1.0, color="#0F766E", linestyle="--", linewidth=1.4)
        ax2.set_yscale("log")
        ax2.yaxis.set_major_formatter(ticker.FuncFormatter(lambda y, _: f"{y:g}x"))
        ax2.set_ylabel("Retired Insns / C Insns [log]")
        ax2.set_xlabel("Benchmark")
        ax2.set_title("Hardware-PMU Retired Instructions Ratio vs. C", fontsize=11.5, pad=6)
    plt.setp(ax2.get_xticklabels(), rotation=20, ha="right")

    sns.despine(fig=fig)
    fig.tight_layout(rect=[0, 0, 0.87, 0.95])
    out_path.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(out_path, dpi=160, bbox_inches="tight")
    plt.close(fig)


def plot_binary_sizes(report: dict, out_path: Path) -> None:
    rows = []
    for bench, bdata in report.get("results", {}).items():
        lmap = bdata.get("languages", {})
        for lang in ordered_langs(lmap):
            b = lmap[lang].get("stripped_binary_bytes")
            if b is not None and b > 0:
                rows.append(
                    {
                        "benchmark": bench,
                        "lang_key": lang,
                        "language": LANG_LABELS.get(lang, lang),
                        "size_kib": float(b) / 1024.0,
                    }
                )
    if not rows:
        return
    df = pd.DataFrame(rows)
    langs_present = [l for l in LANG_ORDER if l in set(df["lang_key"])]
    hue_order = [LANG_LABELS.get(l, l) for l in langs_present]
    palette = {LANG_LABELS.get(l, l): LANG_PALETTE.get(l, "#475569") for l in langs_present}

    fig, ax = plt.subplots(figsize=(12.5, 4.8))
    sns.barplot(
        data=df,
        x="benchmark",
        y="size_kib",
        hue="language",
        hue_order=hue_order,
        palette=palette,
        ax=ax,
        edgecolor="#0F172A",
        linewidth=0.5,
        alpha=0.93,
    )
    ax.axhline(1024.0, color="#DC2626", linestyle=":", linewidth=1.3, label="1 MiB Target Ceiling")
    ax.set_yscale("log")
    ax.yaxis.set_major_formatter(ticker.FuncFormatter(lambda y, _: f"{y:g} KiB"))
    ax.set_ylabel("Stripped Binary Size (KiB) [log]")
    ax.set_xlabel("Benchmark")
    ax.set_title("Standalone Stripped Native Executable Size (Lower is Better)", fontsize=12.5, pad=10)
    plt.setp(ax.get_xticklabels(), rotation=20, ha="right")
    ax.legend(loc="upper left", bbox_to_anchor=(1.01, 1.0), frameon=True, title="Language")
    sns.despine(fig=fig)
    fig.tight_layout(rect=[0, 0, 0.86, 1.0])
    out_path.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(out_path, dpi=160, bbox_inches="tight")
    plt.close(fig)


def plot_scaling_1to16(scaling_data: dict, out_path: Path) -> None:
    rows = []
    for bench, bdata in scaling_data.get("benchmarks", scaling_data.get("results", {})).items():
        points = bdata.get("points", bdata.get("cores", []))
        if isinstance(points, dict):
            iter_pts = [(int(k), v) for k, v in points.items()]
        else:
            iter_pts = [(int(p["cores"]), p) for p in points if "cores" in p]
        for k, pt in sorted(iter_pts):
            sp = pt.get("speedup")
            eff = pt.get("efficiency")
            if sp is not None:
                rows.append(
                    {
                        "benchmark": bench,
                        "cores": k,
                        "speedup": float(sp),
                        "efficiency_pct": float(eff) * 100.0 if eff is not None else (float(sp) / k) * 100.0,
                    }
                )
    if not rows:
        return
    df = pd.DataFrame(rows)
    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(13.5, 4.8))
    fig.suptitle(
        "Zed Hardware-PMU Multicore Scalability Curve (1 to 16 Pinned Cores)",
        fontsize=13.5,
        fontweight="bold",
        y=0.98,
    )
    max_k = int(df["cores"].max())
    sns.lineplot(data=df, x="cores", y="speedup", hue="benchmark", marker="o", linewidth=2.2, ax=ax1)
    ax1.plot([1, max_k], [1, max_k], linestyle="--", color="#94A3B8", linewidth=1.2, label="Ideal Linear")
    ax1.set_title("Speedup T(1) / T(k)")
    ax1.set_xlabel("Pinned CPU Cores (k)")
    ax1.set_ylabel("Speedup (x)")
    ax1.legend(loc="upper left", fontsize=8.5, frameon=True)

    sns.lineplot(
        data=df,
        x="cores",
        y="efficiency_pct",
        hue="benchmark",
        marker="o",
        linewidth=2.2,
        ax=ax2,
        legend=False,
    )
    ax2.axhline(100.0, linestyle="--", color="#94A3B8", linewidth=1.2)
    ax2.set_title("Parallel Efficiency T(1) / (k * T(k))")
    ax2.set_xlabel("Pinned CPU Cores (k)")
    ax2.set_ylabel("Efficiency (%)")
    ax2.set_ylim(0, 115)

    sns.despine(fig=fig)
    fig.tight_layout(rect=[0, 0, 1, 0.93])
    out_path.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(out_path, dpi=160, bbox_inches="tight")
    plt.close(fig)


def main() -> int:
    parser = argparse.ArgumentParser(description="Render Seaborn benchmark charts.")
    parser.add_argument("--bench-json", default="results/bench_full.json", help="Input benchmark JSON")
    parser.add_argument("--scaling-json", default="results/scaling_1to16.json", help="Optional 1..16 scaling JSON")
    parser.add_argument("--http-arena-json", default="results/http_arena.json", help="Optional HttpArena JSON")
    parser.add_argument("--out-dir", default="charts", help="Output chart directory")
    args = parser.parse_args()

    configure_theme()
    out_dir = Path(args.out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)

    generated: list[str] = []
    bench_path = Path(args.bench_json)
    if bench_path.is_file():
        report = json.loads(bench_path.read_text(encoding="utf-8"))
        ov = out_dir / "overview_vs_c.png"
        plot_overview_vs_c(report, ov)
        if ov.exists():
            generated.append(str(ov))
        bs = out_dir / "binary_size.png"
        plot_binary_sizes(report, bs)
        if bs.exists():
            generated.append(str(bs))
        for bench, bdata in report.get("results", {}).items():
            p = out_dir / f"{bench}.png"
            plot_single_benchmark(bench, bdata, p)
            if p.exists():
                generated.append(str(p))

    scaling_path = Path(args.scaling_json)
    if scaling_path.is_file():
        sdata = json.loads(scaling_path.read_text(encoding="utf-8"))
        sp = out_dir / "scaling_1to16.png"
        plot_scaling_1to16(sdata, sp)
        if sp.exists():
            generated.append(str(sp))

    arena_path = Path(args.http_arena_json)
    if arena_path.is_file():
        import importlib.util

        arena_mod_path = Path(__file__).resolve().parent / "plot_http_arena.py"
        if arena_mod_path.is_file():
            spec = importlib.util.spec_from_file_location("plot_http_arena", arena_mod_path)
            if spec and spec.loader:
                mod = importlib.util.module_from_spec(spec)
                spec.loader.exec_module(mod)
                adata = json.loads(arena_path.read_text(encoding="utf-8"))
                for fn, fname in [
                    (mod.plot_throughput, "http_arena_throughput.png"),
                    (mod.plot_latency_pmu, "http_arena_latency_pmu.png"),
                    (mod.plot_protocols_and_resources, "http_arena_protocols.png"),
                ]:
                    ap = out_dir / fname
                    fn(adata, ap)
                    if ap.exists():
                        generated.append(str(ap))

    print(f"PLOT_CHARTS_OK count={len(generated)} dir={out_dir}")
    for g in generated:
        print(f"  {g}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
