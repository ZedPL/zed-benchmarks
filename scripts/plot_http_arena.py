#!/usr/bin/env python3
# /// script
# requires-python = ">=3.11"
# dependencies = [
#   "matplotlib>=3.9",
#   "seaborn>=0.13.2",
#   "pandas>=2.2",
# ]
# ///
"""Generate publication-grade Seaborn charts for the HttpArena benchmark suite.

Reads `results/http_arena.json` and writes three high-resolution PNG charts
under `charts/` (cleanly headless via MPLBACKEND=Agg):
  1. `charts/http_arena_throughput.png`
     - Panel 1: Single-core pinned req/s across all HttpArena categories (log scale,
       dynamic parity count, exact req/s annotations, Zed highlighted)
     - Panel 2: Relative throughput % vs. GCC -O3 C baseline (clean white pill
       labels so the 100% reference line never slashes through text)
  2. `charts/http_arena_latency_pmu.png`
     - Panel 1: In-process monotonic per-request latency (p50 bars + p99 gold diamonds,
       annotated Zed p50 latencies, dynamic headroom above max p99)
     - Panel 2: Hardware-PMU setup-free retired instructions/req (dynamic 1x->8x ratio
       ceiling and generous headroom so annotations never overlap the title)
  3. `charts/http_arena_protocols.png`
     - 2x2 grid: Multi-protocol geometric-mean throughput (annotated), 1-to-16 core
       Zed share-nothing scalability (with right-edge 16c labels), stripped standalone
       ELF binary size vs. 1 MB ceiling (dynamic xlim), and peak RSS by protocol.

Usage:
  python3 scripts/plot_http_arena.py [--input results/http_arena.json] [--out-dir charts]
"""

from __future__ import annotations

import argparse
import json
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
    import matplotlib.ticker as mticker
import numpy as np
import pandas as pd
import seaborn as sns

ROOT = Path(__file__).resolve().parent.parent

LANG_ORDER = ["zed", "c", "rust"]
LANG_DISPLAY = {
    "zed": "Zed (Pure AOT)",
    "c": "C (GCC -O3)",
    "rust": "Rust (rustc -O3)",
}
PALETTE = {
    "Zed (Pure AOT)": "#5B4CE6",
    "C (GCC -O3)": "#266B60",
    "Rust (rustc -O3)": "#D86234",
}
ZED_EDGE = "#1F148C"
ZED_TEXT = "#1F148C"
BG_PANEL = "#F8FAFC"
GRID_COLOR = "#D8E0EA"

PILL_BBOX = dict(boxstyle="round,pad=0.13", facecolor="white", edgecolor="none", alpha=0.86)

SHORT_LABEL = {
    "h1_plaintext": "H1 Plaintext",
    "h1_json": "H1 JSON",
    "h1_pipeline": "H1 Pipeline (16x)",
    "h1_chunked": "H1 Chunked",
    "h1_chunked_upload": "H1 Chunked",
    "h1_multipart": "H1 Multipart",
    "h1_gzip": "H1 Gzip",
    "h1_static": "H1 Static/304",
    "h1_static_etag": "H1 Static/304",
    "h1_db_queries": "H1 DB Queries",
    "h1_db_updates": "H1 DB Updates",
    "h1_routing": "H1 Routing+404",
    "h1_headers": "H1 Headers",
    "h2_multiplex": "H2 Multiplex",
    "h3_quic": "H3 QUIC/QPACK",
    "grpc_h2": "gRPC Unary+Stream",
    "ws_room": "WebSocket Room",
}


def _parse_formats(raw: str) -> list[str]:
    fmts = [f.strip().lower().lstrip(".") for f in raw.split(",") if f.strip()]
    return fmts or ["png", "svg"]


def _save_fig(fig: plt.Figure, out_dir: Path, stem: str, formats: list[str]) -> list[Path]:
    paths: list[Path] = []
    for fmt in formats:
        out_path = out_dir / f"{stem}.{fmt}"
        kwargs: dict[str, Any] = {"bbox_inches": "tight"}
        if fmt == "png":
            kwargs["dpi"] = 220
        fig.savefig(out_path, **kwargs)
        paths.append(out_path)
    plt.close(fig)
    return paths


def configure_theme() -> None:
    sns.set_theme(
        style="whitegrid",
        context="paper",
        font_scale=1.08,
        rc={
            "font.family": "DejaVu Sans",
            "axes.edgecolor": "#CBD5E1",
            "axes.linewidth": 0.9,
            "axes.facecolor": BG_PANEL,
            "figure.facecolor": "white",
            "grid.color": GRID_COLOR,
            "grid.linestyle": "--",
            "grid.linewidth": 0.6,
            "grid.alpha": 0.75,
            "axes.titleweight": "bold",
            "axes.labelweight": "bold",
            "xtick.color": "#1E293B",
            "ytick.color": "#1E293B",
            "text.color": "#0F172A",
        },
    )


def fmt_rps(val: float) -> str:
    if val >= 1_000_000:
        return f"{val / 1_000_000:.2f}M"
    if val >= 1_000:
        return f"{val / 1_000:.1f}k"
    return f"{val:.0f}"


def fmt_insns(val: float) -> str:
    if val >= 1_000_000:
        return f"{val / 1_000_000:.2f}M"
    if val >= 1_000:
        return f"{val / 1_000:.1f}k"
    return f"{val:.0f}"


def fmt_us(us: float) -> str:
    if us >= 1000.0:
        return f"{us / 1000.0:.2f}ms"
    if us >= 10.0:
        return f"{us:.0f}µs"
    if us >= 1.0:
        return f"{us:.1f}µs"
    return f"{us:.2f}µs"


def geomean(vals: list[float]) -> float | None:
    pos = [v for v in vals if v > 0]
    if not pos:
        return None
    return math.exp(sum(math.log(v) for v in pos) / len(pos))


def _nudge_vertical_positions(
    ys: list[float], min_sep: float, y_lo: float, y_hi: float
) -> list[float]:
    if len(ys) <= 1:
        return list(ys)
    order = sorted(range(len(ys)), key=lambda i: ys[i])
    placed = [ys[i] for i in order]
    for k in range(1, len(placed)):
        if placed[k] - placed[k - 1] < min_sep:
            placed[k] = placed[k - 1] + min_sep
    if placed[-1] > y_hi:
        shift = placed[-1] - y_hi
        placed = [p - shift for p in placed]
        for k in range(len(placed) - 2, -1, -1):
            if placed[k + 1] - placed[k] < min_sep:
                placed[k] = placed[k + 1] - min_sep
    placed = [max(y_lo, min(y_hi, p)) for p in placed]
    out = [0.0] * len(ys)
    for idx, val in zip(order, placed):
        out[idx] = val
    return out


def plot_throughput(data: dict[str, Any], out_dir: Path, formats: list[str] | None = None) -> list[Path]:
    workloads = data["workloads"]
    order = [SHORT_LABEL.get(w["id"], w["label"]) for w in workloads]
    rows_abs: list[dict[str, Any]] = []
    rows_rel: list[dict[str, Any]] = []
    zed_pcts: list[float] = []
    parity_ok = 0
    parity_total = 0

    for w in workloads:
        lbl = SHORT_LABEL.get(w["id"], w["label"])
        langs = w["languages"]
        c_rps = float(langs["c"]["throughput_req_s"])
        if w.get("parity", {}).get("fnv64"):
            parity_ok += len(LANG_ORDER)
        parity_total += len(LANG_ORDER)
        for lang in LANG_ORDER:
            rps = float(langs[lang]["throughput_req_s"])
            rows_abs.append({"category": lbl, "language": LANG_DISPLAY[lang], "rps": rps})
            if lang != "c" and c_rps > 0:
                pct = (rps / c_rps) * 100.0
                if lang == "zed":
                    zed_pcts.append(pct)
                rows_rel.append({"category": lbl, "language": LANG_DISPLAY[lang], "pct": pct})

    df_abs = pd.DataFrame(rows_abs)
    df_rel = pd.DataFrame(rows_rel)
    hue_abs = [LANG_DISPLAY[l] for l in LANG_ORDER]
    hue_rel = [LANG_DISPLAY["zed"], LANG_DISPLAY["rust"]]

    fig, (ax1, ax2) = plt.subplots(2, 1, figsize=(14.4, 9.8), sharex=True)

    # Panel 1: Absolute single-core throughput (req/s)
    sns.barplot(
        data=df_abs,
        x="category",
        y="rps",
        hue="language",
        order=order,
        hue_order=hue_abs,
        palette=PALETTE,
        ax=ax1,
        edgecolor="#1E293B",
        linewidth=0.55,
        zorder=3,
    )
    ax1.set_yscale("log")
    rps_min = float(df_abs["rps"].min())
    rps_max = float(df_abs["rps"].max())
    ax1.set_ylim(max(100.0, rps_min * 0.45), rps_max * 5.2)
    ax1.set_ylabel("Throughput (req/s) [log, higher is better]")
    ax1.set_xlabel("")
    ax1.set_title(
        f"Single-Core Pinned Request Throughput ({parity_ok}/{parity_total} Verified Exact FNV-1a Parity)",
        pad=10,
    )
    ax1.yaxis.set_major_formatter(
        mticker.FuncFormatter(
            lambda v, _: (
                f"{v / 1e6:.2f}M" if v >= 1e6 else (f"{v / 1e3:.1f}k" if v >= 1e3 else f"{v:.0f}")
            )
        )
    )
    ax1.legend(title="Implementation", bbox_to_anchor=(1.01, 1.0), loc="upper left", frameon=True)

    for hue_idx, container in enumerate(ax1.containers):
        is_zed = hue_idx == 0
        for bar in container:
            h = bar.get_height()
            if not np.isfinite(h) or h <= 0:
                continue
            if is_zed:
                bar.set_edgecolor(ZED_EDGE)
                bar.set_linewidth(1.4)
                bar.set_zorder(4)
            ax1.annotate(
                fmt_rps(h),
                xy=(bar.get_x() + bar.get_width() / 2.0, h),
                xytext=(0, 3),
                textcoords="offset points",
                ha="center",
                va="bottom",
                fontsize=7.2 if is_zed else 6.8,
                fontweight="bold" if is_zed else "normal",
                color=ZED_TEXT if is_zed else "#334155",
                rotation=62,
                bbox=PILL_BBOX,
                zorder=10,
            )

    # Panel 2: Relative throughput % vs GCC -O3 C baseline
    sns.barplot(
        data=df_rel,
        x="category",
        y="pct",
        hue="language",
        order=order,
        hue_order=hue_rel,
        palette=PALETTE,
        ax=ax2,
        edgecolor="#1E293B",
        linewidth=0.55,
        zorder=3,
    )
    ax2.set_yscale("log")
    pct_min = float(df_rel["pct"].min())
    pct_max = float(df_rel["pct"].max())
    ax2.set_ylim(max(0.01, pct_min * 0.42), max(pct_max * 4.2, 550.0))
    ax2.axhline(
        100.0,
        color=PALETTE["C (GCC -O3)"],
        linestyle="--",
        linewidth=1.35,
        zorder=2,
        label="C (GCC -O3) = 100%",
    )
    ax2.set_ylabel("Throughput vs. C (%) [log]")
    ax2.set_xlabel("HttpArena Category")
    gm_pct = geomean(zed_pcts)
    gm_note = f"  •  Zed Geomean: {gm_pct:.2f}% of C ({100.0 / gm_pct:.0f}× gap)" if gm_pct else ""
    ax2.set_title(f"Relative Throughput Percentage vs. C Baseline (100% = C Parity{gm_note})", pad=10)
    ax2.yaxis.set_major_formatter(mticker.FuncFormatter(lambda v, _: f"{v:g}%"))
    ax2.legend(title="Relative vs. C", bbox_to_anchor=(1.01, 1.0), loc="upper left", frameon=True)

    for hue_idx, container in enumerate(ax2.containers):
        is_zed = hue_idx == 0
        for bar in container:
            h = bar.get_height()
            if not np.isfinite(h) or h <= 0:
                continue
            if is_zed:
                bar.set_edgecolor(ZED_EDGE)
                bar.set_linewidth(1.4)
                bar.set_zorder(4)
            txt = f"{h:.2f}%" if h < 1.0 else (f"{h:.1f}%" if h < 10.0 else f"{h:.0f}%")
            y_off = 5 if (50.0 <= h <= 110.0) else 3
            ax2.annotate(
                txt,
                xy=(bar.get_x() + bar.get_width() / 2.0, h),
                xytext=(0, y_off),
                textcoords="offset points",
                ha="center",
                va="bottom",
                fontsize=7.3,
                fontweight="bold" if is_zed else "normal",
                color=ZED_TEXT if is_zed else "#9A3412",
                rotation=55,
                bbox=PILL_BBOX,
                zorder=10,
            )

    ax2.tick_params(axis="x", rotation=26)
    for lbl in ax2.get_xticklabels():
        lbl.set_ha("right")

    fig.suptitle(
        f"HttpArena Benchmark Suite — Core-0 Throughput & Relative Performance vs. GCC -O3 C (All {len(workloads)} Categories)",
        fontsize=12.8,
        fontweight="bold",
        x=0.44,
        y=0.988,
    )
    sns.despine(fig=fig)
    fig.tight_layout(rect=[0.0, 0.0, 0.86, 0.945])

    return _save_fig(fig, out_dir, "http_arena_throughput", formats or ["png", "svg"])


def plot_latency_pmu(data: dict[str, Any], out_dir: Path, formats: list[str] | None = None) -> list[Path]:
    workloads = data["workloads"]
    order = [SHORT_LABEL.get(w["id"], w["label"]) for w in workloads]
    rows_lat: list[dict[str, Any]] = []
    rows_pmu: list[dict[str, Any]] = []
    max_scale_1x_8x: float | None = None

    for w in workloads:
        lbl = SHORT_LABEL.get(w["id"], w["label"])
        for lang in LANG_ORDER:
            res = w["languages"][lang]
            lat = res["latency_ns"]
            rows_lat.append(
                {
                    "category": lbl,
                    "language": LANG_DISPLAY[lang],
                    "p50_us": float(lat["p50"]) / 1000.0,
                    "p99_us": float(lat["p99"]) / 1000.0,
                }
            )
            pmu_entry = res.get("pmu") or {}
            insns = pmu_entry.get("insns_per_req")
            if insns is not None and insns > 0:
                rows_pmu.append(
                    {
                        "category": lbl,
                        "language": LANG_DISPLAY[lang],
                        "insns_per_req": float(insns),
                    }
                )
                r81 = pmu_entry.get("scale_1x_to_8x")
                if r81 is not None:
                    max_scale_1x_8x = (
                        float(r81) if max_scale_1x_8x is None else max(max_scale_1x_8x, float(r81))
                    )

    df_lat = pd.DataFrame(rows_lat)
    df_pmu = pd.DataFrame(rows_pmu)
    hue_order = [LANG_DISPLAY[l] for l in LANG_ORDER]

    fig, (ax1, ax2) = plt.subplots(2, 1, figsize=(14.4, 10.0), sharex=True)

    # Panel 1: p50 bars + p99 gold diamonds + Zed p50 annotations
    sns.barplot(
        data=df_lat,
        x="category",
        y="p50_us",
        hue="language",
        order=order,
        hue_order=hue_order,
        palette=PALETTE,
        ax=ax1,
        edgecolor="#1E293B",
        linewidth=0.55,
        zorder=3,
    )
    p99_lookup = {(r["category"], r["language"]): r["p99_us"] for _, r in df_lat.iterrows()}
    p99_xs: list[float] = []
    p99_ys: list[float] = []
    for hue_idx, container in enumerate(ax1.containers):
        lang_disp = hue_order[hue_idx]
        is_zed = hue_idx == 0
        for cat_idx, bar in enumerate(container):
            cat_lbl = order[cat_idx]
            h = bar.get_height()
            cx = bar.get_x() + bar.get_width() / 2.0
            p99_v = p99_lookup.get((cat_lbl, lang_disp), h)
            p99_xs.append(cx)
            p99_ys.append(p99_v)
            if is_zed and np.isfinite(h) and h > 0:
                bar.set_edgecolor(ZED_EDGE)
                bar.set_linewidth(1.4)
                bar.set_zorder(4)
                top_y = max(h, p99_v)
                ax1.annotate(
                    fmt_us(h),
                    xy=(cx, top_y),
                    xytext=(0, 6),
                    textcoords="offset points",
                    ha="center",
                    va="bottom",
                    fontsize=7.3,
                    fontweight="bold",
                    color=ZED_TEXT,
                    rotation=60,
                    bbox=PILL_BBOX,
                    zorder=10,
                )

    ax1.scatter(
        p99_xs,
        p99_ys,
        marker="D",
        s=34,
        color="#FACC15",
        edgecolor="#0F172A",
        linewidth=0.85,
        zorder=6,
        label="p99 Latency (diamond)",
    )
    ax1.set_yscale("log")
    min_lat = float(df_lat["p50_us"].min())
    max_lat = max(float(df_lat["p99_us"].max()), float(df_lat["p50_us"].max()))
    ax1.set_ylim(max(0.05, min_lat * 0.45), max_lat * 7.5)
    ax1.set_ylabel("Latency (µs) [log, lower is better]")
    ax1.set_xlabel("")
    ax1.set_title(
        "In-Process Monotonic Per-Request Latency (Bars = p50, Gold Diamonds = p99, Zed p50 Annotated)",
        pad=10,
    )
    ax1.yaxis.set_major_formatter(mticker.FuncFormatter(lambda v, _: f"{v:g} µs"))
    ax1.legend(title="Metric / Language", bbox_to_anchor=(1.01, 1.0), loc="upper left", frameon=True)

    # Panel 2: Setup-free retired instructions/req
    if not df_pmu.empty:
        sns.barplot(
            data=df_pmu,
            x="category",
            y="insns_per_req",
            hue="language",
            order=order,
            hue_order=hue_order,
            palette=PALETTE,
            ax=ax2,
            edgecolor="#1E293B",
            linewidth=0.55,
            legend=False,
            zorder=3,
        )
        ax2.set_yscale("log")
        pmu_min = float(df_pmu["insns_per_req"].min())
        pmu_max = float(df_pmu["insns_per_req"].max())
        # Generous top headroom so rotated labels (e.g. 13.01M) stay well below Panel 2 title.
        ax2.set_ylim(max(100.0, pmu_min * 0.45), pmu_max * 9.5)
        ax2.yaxis.set_major_formatter(
            mticker.FuncFormatter(
                lambda v, _: (
                    f"{v / 1e6:g}M" if v >= 1e6 else (f"{v / 1e3:g}k" if v >= 1e3 else f"{v:g}")
                )
            )
        )
        for hue_idx, container in enumerate(ax2.containers):
            is_zed = hue_idx == 0
            for bar in container:
                h = bar.get_height()
                if not np.isfinite(h) or h <= 0:
                    continue
                if is_zed:
                    bar.set_edgecolor(ZED_EDGE)
                    bar.set_linewidth(1.4)
                    bar.set_zorder(4)
                ax2.annotate(
                    fmt_insns(h),
                    xy=(bar.get_x() + bar.get_width() / 2.0, h),
                    xytext=(0, 3),
                    textcoords="offset points",
                    ha="center",
                    va="bottom",
                    fontsize=7.1 if is_zed else 6.7,
                    fontweight="bold" if is_zed else "normal",
                    color=ZED_TEXT if is_zed else "#334155",
                    rotation=65,
                    bbox=PILL_BBOX,
                    zorder=10,
                )
        ratio_note = f"; max 1x→8x = {max_scale_1x_8x:.2f}x" if max_scale_1x_8x is not None else ""
        ax2.set_title(
            f"Core-0 Hardware-PMU Setup-Free Retired Instructions/Req ((PMU_8x − PMU_1x) / 7N{ratio_note})",
            pad=12,
        )
    else:
        ax2.text(
            0.5, 0.5, "Hardware PMU counters unavailable", ha="center", va="center", transform=ax2.transAxes
        )
        ax2.set_title("Core-0 Hardware-PMU Setup-Free Retired Instructions/Req", pad=12)

    ax2.set_ylabel("Retired Insns / Req [log, lower is better]")
    ax2.set_xlabel("HttpArena Category")
    ax2.tick_params(axis="x", rotation=26)
    for lbl in ax2.get_xticklabels():
        lbl.set_ha("right")

    fig.suptitle(
        "HttpArena — Per-Request Latency (p50 / p99) & Hardware-PMU Retired Instructions per Request",
        fontsize=12.8,
        fontweight="bold",
        x=0.44,
        y=0.988,
    )
    sns.despine(fig=fig)
    fig.tight_layout(rect=[0.0, 0.0, 0.85, 0.945])

    return _save_fig(fig, out_dir, "http_arena_latency_pmu", formats or ["png", "svg"])


def plot_protocols_and_resources(data: dict[str, Any], out_dir: Path, formats: list[str] | None = None) -> list[Path]:
    workloads = data["workloads"]
    proto_order = ["HTTP/1.1", "HTTP/2", "HTTP/3 / QUIC", "gRPC", "WebSocket"]
    hue_order = [LANG_DISPLAY[l] for l in LANG_ORDER]

    proto_rows: list[dict[str, Any]] = []
    rss_rows: list[dict[str, Any]] = []
    for proto in proto_order:
        ws = [w for w in workloads if w["protocol"] == proto]
        if not ws:
            continue
        for lang in LANG_ORDER:
            rps_vals = [float(w["languages"][lang]["throughput_req_s"]) for w in ws]
            gm = geomean(rps_vals) or 0.0
            proto_rows.append({"protocol": proto, "language": LANG_DISPLAY[lang], "gm_rps": gm})
            max_rss_mib = max(float(w["languages"][lang].get("peak_rss_kib") or 0.0) for w in ws) / 1024.0
            rss_rows.append({"protocol": proto, "language": LANG_DISPLAY[lang], "rss_mib": max_rss_mib})

    df_proto = pd.DataFrame(proto_rows)
    df_rss = pd.DataFrame(rss_rows)

    fig, axes = plt.subplots(2, 2, figsize=(15.4, 10.6))

    # 1. Multi-protocol geometric mean throughput (annotated)
    ax = axes[0, 0]
    sns.barplot(
        data=df_proto,
        x="protocol",
        y="gm_rps",
        hue="language",
        order=proto_order,
        hue_order=hue_order,
        palette=PALETTE,
        ax=ax,
        edgecolor="#1E293B",
        linewidth=0.55,
        zorder=3,
    )
    ax.set_yscale("log")
    p_min = float(df_proto["gm_rps"].min())
    p_max = float(df_proto["gm_rps"].max())
    # Generous top headroom so horizontal legend never touches rotated req/s labels.
    ax.set_ylim(max(200.0, p_min * 0.45), p_max * 28.0)
    ax.set_ylabel("Throughput (req/s) [log]")
    ax.set_xlabel("")
    ax.set_title("Multi-Protocol Geometric-Mean Throughput (Core 0)", pad=8)
    ax.yaxis.set_major_formatter(
        mticker.FuncFormatter(
            lambda v, _: (
                f"{v / 1e6:.2f}M" if v >= 1e6 else (f"{v / 1e3:.1f}k" if v >= 1e3 else f"{v:.0f}")
            )
        )
    )
    ax.tick_params(axis="x", rotation=16)
    ax.legend(title="", loc="upper center", ncol=3, frameon=True, fontsize=8.0)
    for hue_idx, container in enumerate(ax.containers):
        is_zed = hue_idx == 0
        for bar in container:
            h = bar.get_height()
            if not np.isfinite(h) or h <= 0:
                continue
            if is_zed:
                bar.set_edgecolor(ZED_EDGE)
                bar.set_linewidth(1.4)
                bar.set_zorder(4)
            ax.annotate(
                fmt_rps(h),
                xy=(bar.get_x() + bar.get_width() / 2.0, h),
                xytext=(0, 3),
                textcoords="offset points",
                ha="center",
                va="bottom",
                fontsize=7.2 if is_zed else 6.8,
                fontweight="bold" if is_zed else "normal",
                color=ZED_TEXT if is_zed else "#334155",
                rotation=50,
                bbox=PILL_BBOX,
                zorder=10,
            )

    # 2. 1-to-16 Core Zed Share-Nothing Scalability
    ax = axes[0, 1]
    scaling = data.get("scaling_1to16") or {}
    s_workloads = scaling.get("workloads") or {}
    s_rows: list[dict[str, Any]] = []
    for wid, sdata in s_workloads.items():
        lbl = SHORT_LABEL.get(wid, sdata.get("label", wid))
        pts = sdata.get("points", [])
        iter_pts = pts.values() if isinstance(pts, dict) else pts
        for pt in iter_pts:
            s_rows.append({"workload": lbl, "cores": int(pt["cores"]), "speedup": float(pt["speedup"])})
    df_s = pd.DataFrame(s_rows)
    if not df_s.empty:
        core_ticks = sorted(int(c) for c in df_s["cores"].unique())
        max_k = max(core_ticks)
        w_order = list(dict.fromkeys(df_s["workload"].tolist()))
        w_colors = sns.color_palette("tab10", n_colors=max(len(w_order), 1))
        w_palette = {w: w_colors[i] for i, w in enumerate(w_order)}
        sns.lineplot(
            data=df_s,
            x="cores",
            y="speedup",
            hue="workload",
            hue_order=w_order,
            palette=w_palette,
            marker="o",
            linewidth=2.0,
            markersize=5.6,
            ax=ax,
            zorder=4,
        )
        ax.plot([1, max_k], [1, max_k], linestyle="--", color="#94A3B8", linewidth=1.2, label="Ideal Linear", zorder=2)
        max_sp = max(float(df_s["speedup"].max()), float(max_k))
        ax.set_xlim(0.5, max_k * 1.18)
        ax.set_ylim(0.0, max_sp * 1.08)
        ax.set_xticks(core_ticks)
        ax.set_xlabel("Pinned Physical Cores (SMT-Free)")
        ax.set_ylabel("Aggregate Throughput Speedup (×)")
        ax.set_title(f"Zed Share-Nothing Multi-Worker Speedup (1–{max_k} Physical Cores)", pad=8)
        ax.legend(title="", loc="upper left", ncol=2, frameon=True, fontsize=7.6)

        end_pts = []
        for w in w_order:
            sub = df_s[df_s["workload"] == w].sort_values("cores")
            if not sub.empty:
                last = sub.iloc[-1]
                end_pts.append((w, int(last["cores"]), float(last["speedup"])))
        if end_pts:
            placed = _nudge_vertical_positions([e[2] for e in end_pts], max_sp * 0.055, 0.4, max_sp * 1.03)
            for (w, c_end, sp), py in zip(end_pts, placed):
                ax.text(
                    c_end + max_k * 0.02,
                    py,
                    f"{sp:.1f}×",
                    va="center",
                    ha="left",
                    fontsize=7.8,
                    fontweight="bold",
                    color=w_palette[w],
                    bbox=PILL_BBOX,
                    zorder=9,
                )
    else:
        ax.text(
            0.5, 0.5, "1-to-16 Core Scaling Skipped / Unavailable", ha="center", va="center", transform=ax.transAxes
        )
        ax.set_title("Zed Share-Nothing Multi-Worker Speedup", pad=8)

    # 3. Stripped Standalone ELF Binary Size vs 1 MB Ceiling
    ax = axes[1, 0]
    sz_map = (data.get("build") or {}).get("stripped_sizes_bytes") or data.get("binary_sizes_bytes") or {}
    candidate_bins = [
        ("zed_main", "Zed H1 (11 cats)", PALETTE["Zed (Pure AOT)"], True),
        ("zed_serve_main", "Zed Live TCP", PALETTE["Zed (Pure AOT)"], True),
        ("zed_h2_main", "Zed H2+HPACK", PALETTE["Zed (Pure AOT)"], True),
        ("zed_h3_main", "Zed H3+QUIC", PALETTE["Zed (Pure AOT)"], True),
        ("zed_grpc_main", "Zed gRPC+PB", PALETTE["Zed (Pure AOT)"], True),
        ("zed_ws_main", "Zed WS+Room", PALETTE["Zed (Pure AOT)"], True),
        ("c", "C (GCC -O3)", PALETTE["C (GCC -O3)"], False),
        ("rust", "Rust (-O3 LTO)", PALETTE["Rust (rustc -O3)"], False),
    ]
    bin_rows = [
        (label, sz_map[key] / 1024.0, color, is_zed)
        for key, label, color, is_zed in candidate_bins
        if key in sz_map and sz_map[key]
    ]
    if bin_rows:
        y_pos = np.arange(len(bin_rows))
        kibs = [r[1] for r in bin_rows]
        max_kib = max(kibs)
        ceiling_kib = 1_000_000 / 1024.0
        xlim_right = max(ceiling_kib * 1.12, max_kib * 1.18)
        bars = ax.barh(
            y_pos,
            kibs,
            color=[r[2] for r in bin_rows],
            edgecolor=[ZED_EDGE if r[3] else "#1E293B" for r in bin_rows],
            linewidth=[1.35 if r[3] else 0.7 for r in bin_rows],
            zorder=3,
        )
        ax.axvline(
            ceiling_kib,
            color="#DC2626",
            linestyle=":",
            linewidth=1.5,
            zorder=4,
            label="1 MB (1,000,000 B) Ceiling",
        )
        ax.set_yticks(y_pos)
        ax.set_yticklabels([r[0] for r in bin_rows])
        ax.invert_yaxis()
        ax.set_xlim(0, xlim_right)
        ax.set_xlabel("Stripped Binary Size (KiB, lower is better)")
        all_under = all(r[1] * 1024.0 < 1_000_000 for r in bin_rows if r[3])
        status = "All Zed ELFs < 1 MB" if all_under else "Check 1 MB Ceiling"
        ax.set_title(f"Standalone Stripped Native ELF Size ({status})", pad=8)
        ax.legend(loc="lower right", frameon=True, fontsize=8.2)
        for bar, (_, val, _, _) in zip(bars, bin_rows):
            if val > xlim_right * 0.45:
                ax.text(
                    val - xlim_right * 0.015,
                    bar.get_y() + bar.get_height() / 2.0,
                    f"{val:.1f} KiB",
                    va="center",
                    ha="right",
                    fontsize=8.2,
                    fontweight="bold",
                    color="white",
                    zorder=6,
                )
            else:
                ax.text(
                    val + xlim_right * 0.015,
                    bar.get_y() + bar.get_height() / 2.0,
                    f"{val:.1f} KiB",
                    va="center",
                    ha="left",
                    fontsize=8.2,
                    color="#1E293B",
                    zorder=6,
                )
    else:
        ax.text(0.5, 0.5, "Binary size data unavailable", ha="center", va="center", transform=ax.transAxes)
        ax.set_title("Standalone Stripped Native ELF Size", pad=8)

    # 4. Peak RSS by Protocol
    ax = axes[1, 1]
    sns.barplot(
        data=df_rss,
        x="protocol",
        y="rss_mib",
        hue="language",
        order=proto_order,
        hue_order=hue_order,
        palette=PALETTE,
        ax=ax,
        edgecolor="#1E293B",
        linewidth=0.55,
        zorder=3,
    )
    max_rss = float(df_rss["rss_mib"].max()) if not df_rss.empty else 4.0
    ax.set_ylim(0, max(max_rss * 1.38, 1.0))
    ax.set_ylabel("Peak RSS (MiB, lower is better)")
    ax.set_xlabel("")
    ax.set_title("Peak Memory RSS by Protocol (Core-0 Execution)", pad=8)
    ax.tick_params(axis="x", rotation=16)
    ax.legend(title="", loc="upper right", frameon=True, fontsize=8.0)
    for hue_idx, container in enumerate(ax.containers):
        is_zed = hue_idx == 0
        for bar in container:
            h = bar.get_height()
            if not np.isfinite(h) or h <= 0:
                continue
            if is_zed:
                bar.set_edgecolor(ZED_EDGE)
                bar.set_linewidth(1.4)
                bar.set_zorder(4)
            ax.annotate(
                f"{h:.1f}",
                xy=(bar.get_x() + bar.get_width() / 2.0, h),
                xytext=(0, 3),
                textcoords="offset points",
                ha="center",
                va="bottom",
                fontsize=7.6,
                fontweight="bold" if is_zed else "normal",
                color=ZED_TEXT if is_zed else "#334155",
                zorder=10,
            )

    fig.suptitle(
        "HttpArena — Multi-Protocol Breakdown, 1-to-16 Core Zed Scalability, Stripped ELF Size & Peak RSS",
        fontsize=12.8,
        fontweight="bold",
        y=0.99,
    )
    sns.despine(fig=fig)
    fig.tight_layout(rect=[0.0, 0.0, 1.0, 0.96])

    return _save_fig(fig, out_dir, "http_arena_protocols", formats or ["png", "svg"])


def _reject_non_finite(token: str) -> Any:
    raise ValueError(f"Non-finite JSON constant not permitted: {token!r}")


def main() -> int:
    parser = argparse.ArgumentParser(description="Generate HttpArena Seaborn charts.")
    parser.add_argument(
        "--json", "--input", dest="input", type=Path, default=ROOT / "results" / "http_arena.json"
    )
    parser.add_argument("--out-dir", type=Path, default=ROOT / "charts")
    parser.add_argument("--formats", default="png,svg", help="Comma-separated output formats (default: png,svg)")
    args = parser.parse_args()
    formats = _parse_formats(args.formats)

    if not args.input.exists():
        raise SystemExit(f"input JSON not found: {args.input}")

    configure_theme()
    args.out_dir.mkdir(parents=True, exist_ok=True)
    data = json.loads(args.input.read_text(encoding="utf-8"), parse_constant=_reject_non_finite)

    generated: list[Path] = []
    generated.extend(plot_throughput(data, args.out_dir, formats))
    generated.extend(plot_latency_pmu(data, args.out_dir, formats))
    generated.extend(plot_protocols_and_resources(data, args.out_dir, formats))
    for path in generated:
        print(f"wrote {path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
