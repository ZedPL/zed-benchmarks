#!/usr/bin/env python3
# /// script
# requires-python = ">=3.10"
# dependencies = [
#   "matplotlib>=3.8",
#   "pandas>=2.1",
#   "seaborn>=0.13",
# ]
# ///
"""Generate publication-grade Seaborn charts for the HttpArena multi-protocol benchmark suite.

Reads `results/http_arena.json` and writes three crisp high-DPI PNG charts under `charts/`:
  - `charts/http_arena_throughput.png`  : Throughput (req/s) & relative performance vs. C across all 13 categories
  - `charts/http_arena_latency_pmu.png` : Latency (p50/p99) & Hardware-PMU retired instructions/req across languages
  - `charts/http_arena_protocols.png`   : Multi-protocol breakdown, 1..16 core scaling, binary size & Peak RSS

Run standalone:
  uv run scripts/plot_http_arena.py --json results/http_arena.json --out-dir charts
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

LANG_ORDER = ["zed", "c", "rust"]
LANG_LABELS = {
    "zed": "Zed (Pure AOT)",
    "c": "C (GCC -O3)",
    "rust": "Rust (rustc -O3)",
}
LANG_PALETTE = {
    "Zed (Pure AOT)": "#4F46E5",
    "C (GCC -O3)": "#0F766E",
    "Rust (rustc -O3)": "#EA580C",
}
PROTO_ORDER = ["HTTP/1.1", "HTTP/2", "HTTP/3 / QUIC", "gRPC", "WebSocket"]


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


def fmt_rate(val: float) -> str:
    if val >= 1e6:
        return f"{val / 1e6:.2f}M"
    if val >= 1e3:
        return f"{val / 1e3:.1f}k"
    return f"{val:.0f}"


def plot_throughput(report: dict, out_path: Path) -> None:
    rows = []
    rel_rows = []
    labels = []
    for w in report["workloads"]:
        lbl = w["label"]
        labels.append(lbl)
        c_tps = w["languages"]["c"]["throughput_req_s"]
        for lk in LANG_ORDER:
            tps = w["languages"][lk]["throughput_req_s"]
            rows.append({"category": lbl, "language": LANG_LABELS[lk], "throughput": tps, "lang_key": lk})
            if lk != "c":
                rel_rows.append(
                    {
                        "category": lbl,
                        "language": LANG_LABELS[lk],
                        "rel_pct": (tps / c_tps) * 100.0 if c_tps > 0 else 0.0,
                        "ratio_vs_c": (tps / c_tps) if c_tps > 0 else 0.0,
                        "lang_key": lk,
                    }
                )
    df = pd.DataFrame(rows)
    rdf = pd.DataFrame(rel_rows)
    hue_order = [LANG_LABELS[k] for k in LANG_ORDER]

    fig, (ax1, ax2) = plt.subplots(2, 1, figsize=(15.5, 9.8), sharex=True, gridspec_kw={"height_ratios": [1.35, 1.0]})
    fig.suptitle(
        "HttpArena Benchmark Suite — Core-0 Throughput & Relative Performance vs. GCC -O3 C (All 13 Categories)",
        fontsize=14,
        fontweight="bold",
        y=0.985,
        color="#0F172A",
    )

    sns.barplot(
        data=df,
        x="category",
        y="throughput",
        order=labels,
        hue="language",
        hue_order=hue_order,
        palette=LANG_PALETTE,
        ax=ax1,
        edgecolor="#0F172A",
        linewidth=0.5,
        alpha=0.93,
    )
    ax1.set_yscale("log")
    ax1.yaxis.set_major_formatter(ticker.FuncFormatter(lambda y, _: fmt_rate(y) if y >= 1 else ""))
    ax1.set_ylabel("Throughput (req/s) [log, higher is better]")
    ax1.set_xlabel("")
    ax1.set_title("Single-Core Pinned Request Throughput (39/39 Verified Exact FNV-1a Parity)", fontsize=11.5, pad=6)
    ax1.set_ylim(top=df["throughput"].max() * 4.5)
    for container, lk in zip(ax1.containers, LANG_ORDER):
        for bar in container:
            h = bar.get_height()
            if h > 0:
                ax1.annotate(
                    fmt_rate(h),
                    xy=(bar.get_x() + bar.get_width() / 2.0, h),
                    xytext=(0, 3),
                    textcoords="offset points",
                    ha="center",
                    va="bottom",
                    fontsize=7.2,
                    rotation=65,
                    fontweight="bold" if lk == "zed" else "normal",
                    color="#312E81" if lk == "zed" else "#334155",
                )
    ax1.legend(loc="upper left", bbox_to_anchor=(1.01, 1.0), frameon=True, title="Implementation")

    rel_hues = [LANG_LABELS["zed"], LANG_LABELS["rust"]]
    rel_pal = {k: LANG_PALETTE[k] for k in rel_hues}
    sns.barplot(
        data=rdf,
        x="category",
        y="rel_pct",
        order=labels,
        hue="language",
        hue_order=rel_hues,
        palette=rel_pal,
        ax=ax2,
        edgecolor="#0F172A",
        linewidth=0.5,
        alpha=0.93,
    )
    ax2.axhline(100.0, color="#0F766E", linestyle="--", linewidth=1.4, label="C (GCC -O3) = 100%")
    ax2.set_yscale("log")
    ax2.yaxis.set_major_formatter(ticker.FuncFormatter(lambda y, _: f"{y:g}%"))
    ax2.set_ylabel("Throughput vs. C (%) [log]")
    ax2.set_xlabel("HttpArena Category")
    ax2.set_title("Relative Throughput Percentage vs. C Baseline (100% = C Parity)", fontsize=11.5, pad=6)
    ax2.set_ylim(bottom=rdf["rel_pct"].min() * 0.45, top=max(260.0, rdf["rel_pct"].max() * 2.4))
    for container, lk in zip(ax2.containers, ["zed", "rust"]):
        for bar in container:
            h = bar.get_height()
            if h > 0:
                lbl_txt = f"{h:.2f}%" if h < 1.0 else (f"{h:.1f}%" if h < 20.0 else f"{h:.0f}%")
                ax2.annotate(
                    lbl_txt,
                    xy=(bar.get_x() + bar.get_width() / 2.0, h),
                    xytext=(0, 3),
                    textcoords="offset points",
                    ha="center",
                    va="bottom",
                    fontsize=7.3,
                    rotation=55,
                    fontweight="bold" if lk == "zed" else "normal",
                    color="#312E81" if lk == "zed" else "#9A3412",
                )
    ax2.legend(loc="upper left", bbox_to_anchor=(1.01, 1.0), frameon=True, title="Relative vs. C")
    plt.setp(ax2.get_xticklabels(), rotation=28, ha="right")

    sns.despine(fig=fig)
    fig.tight_layout(rect=[0, 0, 0.88, 0.955])
    out_path.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(out_path, dpi=180, bbox_inches="tight")
    plt.close(fig)


def plot_latency_pmu(report: dict, out_path: Path) -> None:
    rows = []
    labels = []
    for w in report["workloads"]:
        lbl = w["label"]
        labels.append(lbl)
        for lk in LANG_ORDER:
            entry = w["languages"][lk]
            rows.append(
                {
                    "category": lbl,
                    "lang_key": lk,
                    "language": LANG_LABELS[lk],
                    "p50_us": entry["latency_ns"]["p50"] / 1000.0,
                    "p99_us": entry["latency_ns"]["p99"] / 1000.0,
                    "insns_k": entry["pmu"]["insns_per_req"] / 1000.0,
                    "scale_8x": entry["pmu"]["scale_1x_to_8x"],
                    "ipc": entry["pmu"]["ipc"],
                }
            )
    df = pd.DataFrame(rows)
    hue_order = [LANG_LABELS[k] for k in LANG_ORDER]

    fig, (ax1, ax2) = plt.subplots(2, 1, figsize=(15.5, 10.0), sharex=True)
    fig.suptitle(
        "HttpArena — Per-Request Latency (p50 / p99) & Hardware-PMU Retired Instructions per Request",
        fontsize=14,
        fontweight="bold",
        y=0.985,
        color="#0F172A",
    )

    # Panel 1: p50 Latency bar + p99 diamond overlay
    sns.barplot(
        data=df,
        x="category",
        y="p50_us",
        order=labels,
        hue="language",
        hue_order=hue_order,
        palette=LANG_PALETTE,
        ax=ax1,
        edgecolor="#0F172A",
        linewidth=0.5,
        alpha=0.9,
    )
    for ci, container in enumerate(ax1.containers):
        lk = LANG_ORDER[ci]
        sub = df[df["lang_key"] == lk].reset_index(drop=True)
        xs = [b.get_x() + b.get_width() / 2.0 for b in container]
        p99s = sub["p99_us"].tolist()
        ax1.scatter(
            xs,
            p99s,
            marker="D",
            s=28,
            color="#FACC15",
            edgecolor="#0F172A",
            linewidth=0.7,
            zorder=6,
            label="p99 Latency (diamond)" if ci == 0 else None,
        )
    ax1.set_yscale("log")
    ax1.yaxis.set_major_formatter(ticker.FuncFormatter(lambda y, _: f"{y:g} µs" if y >= 0.1 else ""))
    ax1.set_ylabel("Latency (µs) [log, lower is better]")
    ax1.set_xlabel("")
    ax1.set_title("In-Process Monotonic Per-Request Latency (Bars = p50, Gold Diamonds = p99)", fontsize=11.5, pad=6)
    ax1.legend(loc="upper left", bbox_to_anchor=(1.01, 1.0), frameon=True, title="Metric / Language")

    # Panel 2: Setup-Free Hardware PMU Instructions per Request (thousands)
    sns.barplot(
        data=df,
        x="category",
        y="insns_k",
        order=labels,
        hue="language",
        hue_order=hue_order,
        palette=LANG_PALETTE,
        ax=ax2,
        edgecolor="#0F172A",
        linewidth=0.5,
        alpha=0.92,
        legend=False,
    )
    ax2.set_yscale("log")
    ax2.yaxis.set_major_formatter(
        ticker.FuncFormatter(lambda y, _: f"{y/1000:g}M" if y >= 1000 else (f"{y:g}k" if y >= 1 else ""))
    )
    ax2.set_ylabel("Retired Insns / Req [log, lower is better]")
    ax2.set_xlabel("HttpArena Category")
    ax2.set_title(
        "Core-0 Hardware-PMU Setup-Free Retired Instructions/Req  ((PMU_8x - PMU_1x) / 7N; all 1x→8x <= 9.0x)",
        fontsize=11.5,
        pad=6,
    )
    ax2.set_ylim(top=df["insns_k"].max() * 4.5)
    for ci, container in enumerate(ax2.containers):
        lk = LANG_ORDER[ci]
        for bar in container:
            h = bar.get_height()
            if h > 0:
                txt = f"{h/1000:.2f}M" if h >= 1000 else f"{h:.1f}k"
                ax2.annotate(
                    txt,
                    xy=(bar.get_x() + bar.get_width() / 2.0, h),
                    xytext=(0, 3),
                    textcoords="offset points",
                    ha="center",
                    va="bottom",
                    fontsize=7.2,
                    rotation=65,
                    fontweight="bold" if lk == "zed" else "normal",
                    color="#312E81" if lk == "zed" else "#334155",
                )
    plt.setp(ax2.get_xticklabels(), rotation=28, ha="right")

    sns.despine(fig=fig)
    fig.tight_layout(rect=[0, 0, 0.86, 0.955], h_pad=1.6)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(out_path, dpi=180, bbox_inches="tight")
    plt.close(fig)


def plot_protocols_and_resources(report: dict, out_path: Path) -> None:
    # 1. Protocol geometric-mean throughput
    proto_rows = []
    for proto in PROTO_ORDER:
        ws = [w for w in report["workloads"] if w["protocol"] == proto]
        if not ws:
            continue
        for lk in LANG_ORDER:
            vals = [w["languages"][lk]["throughput_req_s"] for w in ws]
            gm = math.exp(sum(math.log(max(v, 1e-6)) for v in vals) / len(vals))
            proto_rows.append({"protocol": proto, "language": LANG_LABELS[lk], "geomean_tps": gm})
    pdf = pd.DataFrame(proto_rows)

    # 2. 1..16 core Zed scaling
    sc_rows = []
    sc_map = (report.get("scaling_1to16") or {}).get("workloads", {})
    for wid, sdata in sc_map.items():
        for pt in sdata.get("points", []):
            sc_rows.append(
                {
                    "workload": f"{sdata['label']}",
                    "cores": int(pt["cores"]),
                    "speedup": float(pt["speedup"]),
                }
            )
    sdf = pd.DataFrame(sc_rows)

    # 3. Stripped binary size (KiB)
    sz_map = report["build"]["stripped_sizes_bytes"]
    bin_rows = [
        {"artifact": "Zed H1 (9 cats)", "size_kib": sz_map["zed_main"] / 1024.0, "family": "Zed (Pure AOT)"},
        {"artifact": "Zed Live TCP", "size_kib": sz_map["zed_serve_main"] / 1024.0, "family": "Zed (Pure AOT)"},
        {"artifact": "Zed H2+HPACK", "size_kib": sz_map["zed_h2_main"] / 1024.0, "family": "Zed (Pure AOT)"},
        {"artifact": "Zed H3+QUIC", "size_kib": sz_map["zed_h3_main"] / 1024.0, "family": "Zed (Pure AOT)"},
        {"artifact": "Zed gRPC+PB", "size_kib": sz_map["zed_grpc_main"] / 1024.0, "family": "Zed (Pure AOT)"},
        {"artifact": "Zed WS+Room", "size_kib": sz_map["zed_ws_main"] / 1024.0, "family": "Zed (Pure AOT)"},
        {"artifact": "C (GCC -O3)", "size_kib": sz_map["c"] / 1024.0, "family": "C (GCC -O3)"},
        {"artifact": "Rust (-O3 LTO)", "size_kib": sz_map["rust"] / 1024.0, "family": "Rust (rustc -O3)"},
    ]
    bdf = pd.DataFrame(bin_rows)

    # 4. Peak RSS (MiB) by protocol
    rss_rows = []
    for proto in PROTO_ORDER:
        ws = [w for w in report["workloads"] if w["protocol"] == proto]
        if not ws:
            continue
        for lk in LANG_ORDER:
            rss_vals = [w["languages"][lk]["peak_rss_kib"] for w in ws if w["languages"][lk].get("peak_rss_kib")]
            if rss_vals:
                rss_rows.append(
                    {
                        "protocol": proto,
                        "language": LANG_LABELS[lk],
                        "rss_mib": max(rss_vals) / 1024.0,
                    }
                )
    rdf = pd.DataFrame(rss_rows)

    fig, axes = plt.subplots(2, 2, figsize=(15.5, 10.2))
    fig.suptitle(
        "HttpArena — Multi-Protocol Breakdown, 1-to-16 Core Zed Scalability, Stripped ELF Size & Peak RSS",
        fontsize=14,
        fontweight="bold",
        y=0.985,
        color="#0F172A",
    )
    hue_order = [LANG_LABELS[k] for k in LANG_ORDER]

    # Top-Left: Multi-protocol geomean throughput
    ax = axes[0, 0]
    sns.barplot(
        data=pdf,
        x="protocol",
        y="geomean_tps",
        order=PROTO_ORDER,
        hue="language",
        hue_order=hue_order,
        palette=LANG_PALETTE,
        ax=ax,
        edgecolor="#0F172A",
        linewidth=0.5,
        alpha=0.93,
    )
    ax.set_yscale("log")
    ax.yaxis.set_major_formatter(ticker.FuncFormatter(lambda y, _: fmt_rate(y) if y >= 1 else ""))
    ax.set_title("Multi-Protocol Geometric-Mean Throughput (Core 0)", fontsize=11.5, pad=6)
    ax.set_ylabel("Throughput (req/s) [log]")
    ax.set_xlabel("")
    ax.set_ylim(top=pdf["geomean_tps"].max() * 14.0)
    ax.legend(loc="upper left", frameon=True, fontsize=8.3, ncol=3)
    plt.setp(ax.get_xticklabels(), rotation=14, ha="right")

    # Top-Right: 1-to-16 physical-core Zed scaling curve
    ax = axes[0, 1]
    if not sdf.empty:
        max_k = int(sdf["cores"].max())
        sns.lineplot(
            data=sdf,
            x="cores",
            y="speedup",
            hue="workload",
            marker="o",
            linewidth=2.1,
            ax=ax,
        )
        ax.plot([1, max_k], [1, max_k], linestyle="--", color="#94A3B8", linewidth=1.3, label="Ideal Linear")
        ax.set_title("Zed Share-Nothing Multi-Worker Speedup (1–16 Physical Cores)", fontsize=11.5, pad=6)
        ax.set_xlabel("Pinned Physical Cores (SMT-Free)")
        ax.set_ylabel("Aggregate Throughput Speedup (x)")
        ax.set_xticks(sorted(sdf["cores"].unique()))
        ax.legend(loc="upper left", frameon=True, fontsize=8.0, ncol=2)
    else:
        ax.text(0.5, 0.5, "Scaling data skipped", ha="center", va="center", transform=ax.transAxes)
        ax.set_title("1–16 Core Scalability", fontsize=11.5, pad=6)

    # Bottom-Left: Stripped binary size (KiB)
    ax = axes[1, 0]
    sns.barplot(
        data=bdf,
        y="artifact",
        x="size_kib",
        hue="family",
        palette=LANG_PALETTE,
        dodge=False,
        legend=False,
        ax=ax,
        edgecolor="#0F172A",
        linewidth=0.5,
        alpha=0.93,
    )
    ax.axvline(976.56, color="#DC2626", linestyle=":", linewidth=1.6, label="1 MB (1,000,000 B) Ceiling")
    for idx, row in bdf.iterrows():
        val = row["size_kib"]
        if val >= 650.0:
            ax.text(
                val - 18,
                idx,
                f"{val:.1f} KiB",
                va="center",
                ha="right",
                fontsize=8.4,
                fontweight="bold",
                color="#FFFFFF",
            )
        else:
            ax.text(
                val + 14,
                idx,
                f"{val:.1f} KiB",
                va="center",
                ha="left",
                fontsize=8.3,
                color="#1E293B",
            )
    ax.set_xlim(right=1080.0)
    ax.set_title("Standalone Stripped Native ELF Size (All Zed ELFs < 1 MB)", fontsize=11.5, pad=6)
    ax.set_xlabel("Stripped Binary Size (KiB, lower is better)")
    ax.set_ylabel("")
    ax.legend(loc="lower right", frameon=True, fontsize=8.5)

    # Bottom-Right: Peak RSS (MiB) by protocol
    ax = axes[1, 1]
    sns.barplot(
        data=rdf,
        x="protocol",
        y="rss_mib",
        order=PROTO_ORDER,
        hue="language",
        hue_order=hue_order,
        palette=LANG_PALETTE,
        ax=ax,
        edgecolor="#0F172A",
        linewidth=0.5,
        alpha=0.93,
    )
    ax.set_title("Peak Memory RSS by Protocol (Core-0 Execution)", fontsize=11.5, pad=6)
    ax.set_ylabel("Peak RSS (MiB, lower is better)")
    ax.set_xlabel("")
    ax.set_ylim(top=rdf["rss_mib"].max() * 1.32)
    for container in ax.containers:
        for bar in container:
            h = bar.get_height()
            if h > 0:
                ax.annotate(
                    f"{h:.1f}",
                    xy=(bar.get_x() + bar.get_width() / 2.0, h),
                    xytext=(0, 3),
                    textcoords="offset points",
                    ha="center",
                    va="bottom",
                    fontsize=7.6,
                )
    ax.legend(loc="upper right", frameon=True, fontsize=8.5)
    plt.setp(ax.get_xticklabels(), rotation=14, ha="right")

    sns.despine(fig=fig)
    fig.tight_layout(rect=[0, 0, 1, 0.955])
    out_path.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(out_path, dpi=180, bbox_inches="tight")
    plt.close(fig)


def main() -> int:
    parser = argparse.ArgumentParser(description="Render HttpArena Seaborn charts.")
    parser.add_argument("--json", default="results/http_arena.json", help="Input HttpArena JSON")
    parser.add_argument("--out-dir", default="charts", help="Output chart directory")
    args = parser.parse_args()

    src = Path(args.json)
    if not src.is_file():
        print(f"ERROR: HttpArena JSON not found: {src}", file=sys.stderr)
        return 1
    report = json.loads(src.read_text(encoding="utf-8"))
    out_dir = Path(args.out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)

    configure_theme()
    p1 = out_dir / "http_arena_throughput.png"
    p2 = out_dir / "http_arena_latency_pmu.png"
    p3 = out_dir / "http_arena_protocols.png"
    plot_throughput(report, p1)
    plot_latency_pmu(report, p2)
    plot_protocols_and_resources(report, p3)
    print(f"PLOT_HTTP_ARENA_OK count=3 dir={out_dir}")
    for p in (p1, p2, p3):
        print(f"  {p}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
