#!/usr/bin/env python3
# /// script
# requires-python = ">=3.11"
# dependencies = [
#   "matplotlib>=3.9",
#   "seaborn>=0.13.2",
#   "pandas>=2.2",
# ]
# ///
"""Generate publication-grade Seaborn benchmark charts from results/bench_full.json
and results/scaling_1to16.json.

All charts render cleanly headless (MPLBACKEND=Agg) with consistent typography,
explicit Zed visual emphasis, exact ratio-vs-C annotations, and dynamic axis
headroom to prevent label clipping or legend overlap.

Usage:
  python3 scripts/plot_charts.py [--input results/bench_full.json]
                                 [--scaling results/scaling_1to16.json]
                                 [--out-dir charts]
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

# Cohesive, colorblind-friendly palette with Zed highlighted in vivid indigo.
LANG_ORDER = ["zed", "c", "cpp", "rust", "go", "java", "julia", "python"]
LANG_DISPLAY = {
    "zed": "Zed",
    "c": "C (GCC -O3)",
    "cpp": "C++ (G++ -O3)",
    "rust": "Rust",
    "go": "Go",
    "java": "Java",
    "julia": "Julia",
    "python": "Python",
}
PALETTE = {
    "Zed": "#5B4CE6",
    "C (GCC -O3)": "#266B60",
    "C++ (G++ -O3)": "#2D8A7B",
    "Rust": "#D86234",
    "Go": "#2380B2",
    "Java": "#9F5B24",
    "Julia": "#8D5AD7",
    "Python": "#6E7B8B",
}
ZED_EDGE = "#1F148C"
ZED_TEXT = "#1F148C"
MUTED_TEXT = "#2A3441"
BG_PANEL = "#F8FAFC"
GRID_COLOR = "#D8E0EA"

PILL_BBOX = dict(boxstyle="round,pad=0.14", facecolor="white", edgecolor="none", alpha=0.84)


def configure_theme() -> None:
    sns.set_theme(
        style="whitegrid",
        context="paper",
        font_scale=1.1,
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


def fmt_ms(ms: float) -> str:
    if ms < 1.0:
        return f"{ms * 1000.0:.0f} µs"
    if ms < 10.0:
        return f"{ms:.2f} ms"
    if ms < 100.0:
        return f"{ms:.1f} ms"
    if ms < 10_000.0:
        return f"{ms:.0f} ms"
    return f"{ms / 1000.0:.2f} s"


def fmt_insns(n: float) -> str:
    if n >= 1e12:
        return f"{n / 1e12:.2f}T"
    if n >= 1e9:
        v = n / 1e9
        return f"{v:.0f}B" if v >= 100 else (f"{v:.1f}B" if v >= 10 else f"{v:.2f}B")
    if n >= 1e6:
        return f"{n / 1e6:.1f}M"
    if n >= 1e3:
        return f"{n / 1e3:.0f}K"
    return f"{n:.0f}"


def fmt_ratio(ratio: float) -> str:
    if ratio < 10.0:
        return f"{ratio:.2f}x"
    if ratio < 100.0:
        return f"{ratio:.1f}x"
    return f"{ratio:.0f}x"


def fmt_rss(kib: float) -> str:
    mib = kib / 1024.0
    if mib < 100.0:
        return f"{mib:.1f} MiB"
    return f"{mib:.0f} MiB"


def geomean(vals: list[float]) -> float | None:
    pos = [v for v in vals if v > 0]
    if not pos:
        return None
    return math.exp(sum(math.log(v) for v in pos) / len(pos))


def _style_zed_bars_vertical(
    ax: plt.Axes,
    hue_order: list[str],
    n_groups: int,
    zed_label: str = "Zed",
    annotate_fmt: Any = None,
) -> None:
    """Emphasize Zed bars in a grouped vertical barplot and optionally annotate them."""
    if zed_label not in hue_order or n_groups == 0:
        return
    zed_hue_idx = hue_order.index(zed_label)
    if zed_hue_idx >= len(ax.containers):
        return
    container = ax.containers[zed_hue_idx]
    for patch in container:
        h = patch.get_height()
        if not np.isfinite(h) or h <= 0:
            continue
        patch.set_edgecolor(ZED_EDGE)
        patch.set_linewidth(1.55)
        patch.set_zorder(4)
        if annotate_fmt is not None:
            ax.annotate(
                annotate_fmt(h),
                xy=(patch.get_x() + patch.get_width() / 2.0, h),
                xytext=(0, 4),
                textcoords="offset points",
                ha="center",
                va="bottom",
                fontsize=7.6,
                fontweight="bold",
                color=ZED_TEXT,
                rotation=65,
                bbox=PILL_BBOX,
                zorder=10,
            )


def _nudge_vertical_positions(
    ys: list[float], min_sep: float, y_lo: float, y_hi: float
) -> list[float]:
    """Spread closely packed right-edge labels so curves never collide."""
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


def _get_benches_map(data: dict[str, Any]) -> dict[str, Any]:
    return data.get("results") or data.get("benchmarks") or {}


def _get_langs_map(bdata: dict[str, Any]) -> dict[str, Any]:
    return bdata.get("languages") or bdata.get("results") or {}


def _get_cold_ms(lrec: dict[str, Any]) -> float:
    cold = lrec.get("cold") or lrec.get("wall_ms") or {}
    return float(cold.get("median_ms", cold.get("median", 0.0)))


def _get_warm_ms(lrec: dict[str, Any]) -> float | None:
    warm = lrec.get("warm") or lrec.get("warm_ms")
    if not isinstance(warm, dict):
        return None
    val = warm.get("median_ms", warm.get("median"))
    return float(val) if val is not None else None


def _get_rss_kib(lrec: dict[str, Any]) -> float:
    val = lrec.get("peak_rss_kib", lrec.get("max_rss_kib", 0))
    return float(val or 0.0)


def _get_binary_bytes(lrec: dict[str, Any]) -> int | None:
    val = lrec.get("stripped_binary_bytes", lrec.get("binary_bytes"))
    return int(val) if val else None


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


def plot_overview_vs_c(data: dict[str, Any], out_dir: Path, formats: list[str] | None = None) -> list[Path]:
    """Two-panel overview: (top) wall-time ratio vs C; (bottom) retired-insns ratio vs C."""
    rows: list[dict[str, Any]] = []
    bench_order: list[str] = []
    zed_wall_ratios: list[float] = []
    zed_insn_ratios: list[float] = []

    for bname, bdata in _get_benches_map(data).items():
        langs = _get_langs_map(bdata)
        if "c" not in langs:
            continue
        c_wall = _get_cold_ms(langs["c"])
        c_insns = (langs["c"].get("pmu") or {}).get("instructions")
        if c_wall <= 0:
            continue
        bench_order.append(bname)
        for lang in LANG_ORDER:
            if lang == "c" or lang not in langs:
                continue
            r = langs[lang]
            w_ratio = _get_cold_ms(r) / c_wall
            i_val = (r.get("pmu") or {}).get("instructions")
            i_ratio = (i_val / c_insns) if (i_val and c_insns) else np.nan
            if lang == "zed":
                zed_wall_ratios.append(w_ratio)
                if np.isfinite(i_ratio):
                    zed_insn_ratios.append(float(i_ratio))
            rows.append(
                {
                    "benchmark": bname,
                    "language": LANG_DISPLAY[lang],
                    "wall_ratio": w_ratio,
                    "insns_ratio": i_ratio,
                }
            )

    df = pd.DataFrame(rows)
    if df.empty:
        raise ValueError("No benchmark records with C baseline found for overview chart.")

    hue_order = [LANG_DISPLAY[l] for l in LANG_ORDER if l != "c" and LANG_DISPLAY[l] in df["language"].values]
    n_benches = len(bench_order)

    fig_w = min(25.0, max(12.2, 1.25 * n_benches + 2.6))
    fig, (ax_w, ax_i) = plt.subplots(2, 1, figsize=(fig_w, 9.8), sharex=True)

    # Panel 1: Cold wall-clock ratio vs C
    sns.barplot(
        data=df,
        x="benchmark",
        y="wall_ratio",
        hue="language",
        order=bench_order,
        hue_order=hue_order,
        palette=PALETTE,
        ax=ax_w,
        edgecolor="#1E293B",
        linewidth=0.55,
        zorder=3,
    )
    ax_w.set_yscale("log")
    w_min = float(df["wall_ratio"].min())
    w_max = float(df["wall_ratio"].max())
    ax_w.set_ylim(min(0.25, w_min * 0.65), w_max * 5.0)
    ax_w.axhline(
        1.0,
        color=PALETTE["C (GCC -O3)"],
        linestyle="--",
        linewidth=1.35,
        zorder=2,
        label="C (GCC -O3) = 1.0x",
    )
    _style_zed_bars_vertical(ax_w, hue_order, n_benches, annotate_fmt=fmt_ratio)
    ax_w.set_ylabel("Wall Time / C Wall Time [log]")
    ax_w.set_xlabel("")
    ax_w.set_title("Cold Wall-Clock Ratio vs. C (Zed Bars Annotated)", pad=8)
    ax_w.yaxis.set_major_formatter(mticker.FuncFormatter(lambda v, _: f"{v:g}x"))
    ax_w.legend(title="Language", bbox_to_anchor=(1.01, 1.0), loc="upper left", frameon=True, fontsize=8.8)

    # Panel 2: Retired instructions ratio vs C
    df_i = df.dropna(subset=["insns_ratio"])
    if not df_i.empty:
        sns.barplot(
            data=df_i,
            x="benchmark",
            y="insns_ratio",
            hue="language",
            order=bench_order,
            hue_order=hue_order,
            palette=PALETTE,
            ax=ax_i,
            edgecolor="#1E293B",
            linewidth=0.55,
            legend=False,
            zorder=3,
        )
        ax_i.set_yscale("log")
        i_min = float(df_i["insns_ratio"].min())
        i_max = float(df_i["insns_ratio"].max())
        ax_i.set_ylim(min(0.20, i_min * 0.65), i_max * 5.0)
        ax_i.axhline(1.0, color=PALETTE["C (GCC -O3)"], linestyle="--", linewidth=1.35, zorder=2)
        _style_zed_bars_vertical(ax_i, hue_order, n_benches, annotate_fmt=fmt_ratio)
        ax_i.yaxis.set_major_formatter(mticker.FuncFormatter(lambda v, _: f"{v:g}x"))
    else:
        ax_i.text(0.5, 0.5, "PMU instruction counts unavailable", ha="center", va="center", transform=ax_i.transAxes)

    ax_i.set_ylabel("Retired Insns / C Insns [log]")
    ax_i.set_xlabel("Benchmark")
    ax_i.set_title("Hardware-PMU Retired Instructions Ratio vs. C (Zed Bars Annotated)", pad=8)
    ax_i.tick_params(axis="x", rotation=32 if n_benches >= 12 else 22)
    for lbl in ax_i.get_xticklabels():
        lbl.set_ha("right")

    gm_w = geomean(zed_wall_ratios)
    gm_i = geomean(zed_insn_ratios)
    subtitle_parts = ["1.0x = C Parity, Lower is Better"]
    if gm_w is not None:
        subtitle_parts.append(f"Zed Geomean Wall: {fmt_ratio(gm_w)} C")
    if gm_i is not None:
        subtitle_parts.append(f"Zed Geomean Insns: {fmt_ratio(gm_i)} C")

    fig.suptitle(
        "Cross-Language Overview Relative to GCC -O3 C\n" + "  •  ".join(subtitle_parts),
        fontsize=12.4,
        fontweight="bold",
        x=0.45,
        y=0.985,
    )
    sns.despine(fig=fig)
    fig.tight_layout(rect=[0.0, 0.0, 0.87, 0.925])

    return _save_fig(fig, out_dir, "overview_vs_c", formats or ["png", "svg"])


def plot_single_benchmark(bname: str, bdata: dict[str, Any], out_dir: Path, formats: list[str] | None = None) -> list[Path]:
    """Three-panel chart for one benchmark: wall time (with vs-C ratio), PMU insns, Peak RSS."""
    langs = _get_langs_map(bdata)
    n_val = bdata.get("n", bdata.get("bench_n", 0))
    domain = bdata.get("domain", "")
    c_wall = _get_cold_ms(langs["c"]) if "c" in langs else None
    c_insns = (langs["c"].get("pmu") or {}).get("instructions") if "c" in langs else None

    rows: list[dict[str, Any]] = []
    for lang in LANG_ORDER:
        if lang not in langs:
            continue
        r = langs[lang]
        wall_med = _get_cold_ms(r)
        warm_med = _get_warm_ms(r)
        insns = (r.get("pmu") or {}).get("instructions")
        rss_kib = _get_rss_kib(r)
        rows.append(
            {
                "lang_key": lang,
                "language": LANG_DISPLAY[lang],
                "wall_ms": wall_med,
                "wall_ratio": (wall_med / c_wall) if (c_wall and c_wall > 0) else np.nan,
                "warm_ms": float(warm_med) if warm_med is not None else np.nan,
                "insns_b": (float(insns) / 1e9) if insns else np.nan,
                "insns_raw": float(insns) if insns else np.nan,
                "insns_ratio": (float(insns) / c_insns) if (insns and c_insns and c_insns > 0) else np.nan,
                "rss_mib": rss_kib / 1024.0 if rss_kib > 0 else np.nan,
                "rss_kib": rss_kib,
            }
        )

    df = pd.DataFrame(rows)
    if df.empty:
        raise ValueError(f"Benchmark '{bname}' has no language results.")

    lang_order = df["language"].tolist()
    fig_h = max(3.6, 0.48 * len(lang_order) + 1.25)
    fig, axes = plt.subplots(1, 3, figsize=(17.2, fig_h), sharey=True)

    # Panel 1: Wall Time (ms) + exact ratio vs C
    ax = axes[0]
    sns.barplot(
        data=df,
        y="language",
        x="wall_ms",
        hue="language",
        order=lang_order,
        palette=PALETTE,
        dodge=False,
        legend=False,
        ax=ax,
        edgecolor="#1E293B",
        linewidth=0.65,
        zorder=3,
    )
    ax.set_xscale("log")
    has_warm = bool(df["warm_ms"].notna().any())
    w_min = float(df["wall_ms"].min())
    w_max = float(df["wall_ms"].max())
    # Wide log headroom so long labels like "648 ms (3.01x C; warm 242 ms)" and sub-ms hello_world bars never clip.
    right_mult = 48.0 if has_warm else 16.0
    ax.set_xlim(max(1e-3, w_min * 0.45), w_max * right_mult)
    ax.set_xlabel("Median wall time (ms) [log]")
    ax.set_ylabel("")
    ax.set_title("Wall Time & Ratio vs. C (lower is better)", pad=12)

    warm_plotted = False
    for patch, row in zip(ax.patches, df.itertuples(index=False)):
        y_mid = patch.get_y() + patch.get_height() / 2.0
        is_zed = row.lang_key == "zed"
        if is_zed:
            patch.set_edgecolor(ZED_EDGE)
            patch.set_linewidth(1.65)
            patch.set_zorder(4)
        ratio_txt = f" ({fmt_ratio(row.wall_ratio)} C)" if np.isfinite(row.wall_ratio) else ""
        if np.isfinite(row.warm_ms):
            ax.scatter(
                [row.warm_ms],
                [y_mid],
                marker="D",
                s=44,
                color="#FACC15",
                edgecolor="#0F172A",
                linewidth=0.9,
                zorder=6,
                label="Warm JIT" if not warm_plotted else None,
            )
            warm_plotted = True
            label = f"{fmt_ms(row.wall_ms)}{ratio_txt}; warm {fmt_ms(row.warm_ms)}"
        else:
            label = f"{fmt_ms(row.wall_ms)}{ratio_txt}"
        ax.text(
            row.wall_ms * 1.15,
            y_mid,
            label,
            va="center",
            ha="left",
            fontsize=8.0,
            fontweight="bold" if is_zed else "normal",
            color=ZED_TEXT if is_zed else MUTED_TEXT,
            bbox=PILL_BBOX,
            zorder=8,
        )
    if warm_plotted:
        ax.legend(
            loc="lower right",
            bbox_to_anchor=(1.0, 1.01),
            frameon=True,
            fontsize=7.8,
            borderpad=0.3,
        )

    # Panel 2: Hardware-PMU Retired Instructions + exact ratio vs C
    ax = axes[1]
    df_i = df.dropna(subset=["insns_b"])
    if not df_i.empty:
        sns.barplot(
            data=df_i,
            y="language",
            x="insns_b",
            hue="language",
            order=lang_order,
            palette=PALETTE,
            dodge=False,
            legend=False,
            ax=ax,
            edgecolor="#1E293B",
            linewidth=0.65,
            zorder=3,
        )
        ax.set_xscale("log")
        i_min = float(df_i["insns_b"].min())
        i_max = float(df_i["insns_b"].max())
        ax.set_xlim(max(1e-6, i_min * 0.45), i_max * 16.0)
        row_by_lang = {r.language: r for r in df_i.itertuples(index=False)}
        for idx, patch in enumerate(ax.patches):
            if idx >= len(lang_order):
                break
            lang_disp = lang_order[idx]
            row = row_by_lang.get(lang_disp)
            if row is None or not np.isfinite(row.insns_b) or row.insns_b <= 0:
                continue
            y_mid = patch.get_y() + patch.get_height() / 2.0
            is_zed = row.lang_key == "zed"
            if is_zed:
                patch.set_edgecolor(ZED_EDGE)
                patch.set_linewidth(1.65)
                patch.set_zorder(4)
            ratio_txt = f" ({fmt_ratio(row.insns_ratio)} C)" if np.isfinite(row.insns_ratio) else ""
            ax.text(
                row.insns_b * 1.15,
                y_mid,
                f"{fmt_insns(row.insns_raw)}{ratio_txt}",
                va="center",
                ha="left",
                fontsize=8.0,
                fontweight="bold" if is_zed else "normal",
                color=ZED_TEXT if is_zed else MUTED_TEXT,
                bbox=PILL_BBOX,
                zorder=8,
            )
    else:
        ax.text(0.5, 0.5, "PMU unavailable", ha="center", va="center", transform=ax.transAxes)
    ax.set_xlabel("Billions of retired instructions [log]")
    ax.set_ylabel("")
    ax.set_title("Retired Instructions (PMU, lower is better)", pad=12)

    # Panel 3: Peak RSS (MiB)
    ax = axes[2]
    df_r = df.dropna(subset=["rss_mib"])
    if not df_r.empty:
        sns.barplot(
            data=df_r,
            y="language",
            x="rss_mib",
            hue="language",
            order=lang_order,
            palette=PALETTE,
            dodge=False,
            legend=False,
            ax=ax,
            edgecolor="#1E293B",
            linewidth=0.65,
            zorder=3,
        )
        ax.set_xscale("log")
        r_min = float(df_r["rss_mib"].min())
        r_max = float(df_r["rss_mib"].max())
        ax.set_xlim(max(0.25, r_min * 0.55), r_max * 5.8)
        row_by_lang = {r.language: r for r in df_r.itertuples(index=False)}
        for idx, patch in enumerate(ax.patches):
            if idx >= len(lang_order):
                break
            lang_disp = lang_order[idx]
            row = row_by_lang.get(lang_disp)
            if row is None or not np.isfinite(row.rss_mib) or row.rss_mib <= 0:
                continue
            y_mid = patch.get_y() + patch.get_height() / 2.0
            is_zed = row.lang_key == "zed"
            if is_zed:
                patch.set_edgecolor(ZED_EDGE)
                patch.set_linewidth(1.65)
                patch.set_zorder(4)
            ax.text(
                row.rss_mib * 1.15,
                y_mid,
                fmt_rss(row.rss_kib),
                va="center",
                ha="left",
                fontsize=8.0,
                fontweight="bold" if is_zed else "normal",
                color=ZED_TEXT if is_zed else MUTED_TEXT,
                bbox=PILL_BBOX,
                zorder=8,
            )
    else:
        ax.text(0.5, 0.5, "RSS unavailable", ha="center", va="center", transform=ax.transAxes)
    ax.set_xlabel("Peak RSS (MiB) [log]")
    ax.set_ylabel("")
    ax.set_title("Peak Memory RSS (lower is better)", pad=12)

    fig.suptitle(
        f"{bname}  (N = {n_val:,}  •  domain: {domain})",
        fontsize=13.0,
        fontweight="bold",
        y=1.02,
    )
    sns.despine(fig=fig)
    fig.tight_layout()

    return _save_fig(fig, out_dir, bname, formats or ["png", "svg"])


def plot_binary_sizes(data: dict[str, Any], out_dir: Path, formats: list[str] | None = None) -> list[Path]:
    """Stripped native executable size comparison across AOT languages."""
    aot_langs = ["zed", "c", "cpp", "rust", "go"]
    rows: list[dict[str, Any]] = []
    bench_order: list[str] = []

    for bname, bdata in _get_benches_map(data).items():
        langs = _get_langs_map(bdata)
        bench_order.append(bname)
        for lang in aot_langs:
            if lang not in langs:
                continue
            sz = _get_binary_bytes(langs[lang])
            if sz:
                rows.append(
                    {
                        "benchmark": bname,
                        "language": LANG_DISPLAY[lang],
                        "size_kib": sz / 1024.0,
                    }
                )

    df = pd.DataFrame(rows)
    if df.empty:
        raise ValueError("No AOT stripped_binary_bytes records found for binary_size chart.")

    hue_order = [LANG_DISPLAY[l] for l in aot_langs if LANG_DISPLAY[l] in df["language"].values]
    n_benches = len(bench_order)

    fig_w = min(24.0, max(11.6, 1.15 * n_benches + 2.4))
    fig, ax = plt.subplots(figsize=(fig_w, 5.8))
    sns.barplot(
        data=df,
        x="benchmark",
        y="size_kib",
        hue="language",
        order=bench_order,
        hue_order=hue_order,
        palette=PALETTE,
        ax=ax,
        edgecolor="#1E293B",
        linewidth=0.55,
        zorder=3,
    )
    ax.set_yscale("log")
    s_min = float(df["size_kib"].min())
    s_max = float(df["size_kib"].max())
    ax.set_ylim(max(0.2, s_min * 0.55), max(1024.0 * 2.4, s_max * 2.8))
    ax.axhline(
        1024.0,
        color="#DC2626",
        linestyle=":",
        linewidth=1.35,
        zorder=2,
        label="1 MiB Target Ceiling (1024 KiB)",
    )
    _style_zed_bars_vertical(
        ax,
        hue_order,
        n_benches,
        annotate_fmt=lambda v: f"{v:.1f} KiB" if v < 10.0 else f"{v:.0f} KiB",
    )
    ax.set_ylabel("Stripped Binary Size (KiB) [log]")
    ax.set_xlabel("Benchmark")
    ax.set_title("Standalone Stripped Native Executable Size (Lower is Better; Zed Bars Annotated)", pad=10)
    ax.yaxis.set_major_formatter(mticker.FuncFormatter(lambda v, _: f"{v:g} KiB"))
    ax.tick_params(axis="x", rotation=32 if n_benches >= 12 else 22)
    for lbl in ax.get_xticklabels():
        lbl.set_ha("right")
    ax.legend(title="Language", bbox_to_anchor=(1.01, 1.0), loc="upper left", frameon=True, fontsize=8.8)

    sns.despine(fig=fig)
    fig.tight_layout(rect=[0.0, 0.0, 0.86, 1.0])

    return _save_fig(fig, out_dir, "binary_size", formats or ["png", "svg"])


def _extract_point_wall_ms(pt: dict[str, Any]) -> float | None:
    for key in ("wall", "wall_ms"):
        if key in pt and pt[key] is not None:
            wm = pt[key]
            if isinstance(wm, dict):
                v = wm.get("median_ms", wm.get("median"))
                return float(v) if v is not None else None
            return float(wm)
    if "wall_ms" in pt:
        wm = pt["wall_ms"]
        if isinstance(wm, dict):
            v = wm.get("median_ms", wm.get("median"))
            return float(v) if v is not None else None
        return float(wm)
    if "median_ms" in pt:
        return float(pt["median_ms"])
    return None


def plot_scaling_1to16(scaling_data: dict[str, Any], out_dir: Path, formats: list[str] | None = None) -> list[Path]:
    """Two-panel 1-to-16 core scaling chart: Speedup vs. Parallel Efficiency."""
    rows: list[dict[str, Any]] = []
    benches_map = scaling_data.get("benchmarks", scaling_data.get("results", {}))
    for bname, bdata in benches_map.items():
        variant = bdata.get("variant")
        label = f"{bname} [{variant}]" if variant else bname
        points = bdata.get("points", bdata.get("cores", {}))
        if isinstance(points, dict):
            iter_pts = [(int(k), v) for k, v in points.items()]
        else:
            iter_pts = [(int(p["cores"]), p) for p in points]
        iter_pts.sort(key=lambda kv: kv[0])
        if not iter_pts:
            continue
        t1 = None
        for k, v in iter_pts:
            if k == 1:
                t1 = _extract_point_wall_ms(v)
                break
        if not t1 or t1 <= 0:
            continue
        for k, v in iter_pts:
            tk = _extract_point_wall_ms(v)
            if not tk or tk <= 0:
                continue
            speedup = t1 / tk
            rows.append(
                {
                    "benchmark": label,
                    "cores": k,
                    "wall_ms": tk,
                    "speedup": speedup,
                    "efficiency": (speedup / k) * 100.0,
                }
            )

    df = pd.DataFrame(rows)
    if df.empty:
        raise ValueError("scaling_1to16.json contained no valid scaling points.")

    core_ticks = sorted(int(c) for c in df["cores"].unique())
    max_k = max(core_ticks)
    benches = list(dict.fromkeys(df["benchmark"].tolist()))
    palette_name = "tab10" if len(benches) <= 10 else "husl"
    colors = sns.color_palette(palette_name, n_colors=max(len(benches), 1))
    b_palette = {b: colors[i] for i, b in enumerate(benches)}

    fig_h = max(5.6, 0.34 * len(benches) + 2.8)
    fig, (ax_s, ax_e) = plt.subplots(1, 2, figsize=(14.4, fig_h), sharex=True)

    # Panel 1: Speedup vs Ideal Linear
    ax_s.plot(
        [1, max_k],
        [1, max_k],
        linestyle="--",
        color="#94A3B8",
        linewidth=1.25,
        label="Ideal Linear (k×)",
        zorder=2,
    )
    sns.lineplot(
        data=df,
        x="cores",
        y="speedup",
        hue="benchmark",
        hue_order=benches,
        palette=b_palette,
        marker="o",
        linewidth=2.1,
        markersize=6.2,
        ax=ax_s,
        zorder=4,
    )
    max_speedup = max(float(df["speedup"].max()), float(max_k))
    ax_s.set_xlim(0.5, max_k * 1.18)
    ax_s.set_ylim(0.0, max_speedup * 1.10)
    ax_s.set_xticks(core_ticks)
    ax_s.set_xlabel("Pinned Physical Cores / ZED_THREADS (k)")
    ax_s.set_ylabel("Speedup (T₁ / Tₖ)")
    ax_s.set_title("Multi-Core Speedup vs. Ideal Linear", pad=8)
    handles_s, labels_s = ax_s.get_legend_handles_labels()
    if ax_s.get_legend() is not None:
        ax_s.get_legend().remove()

    end_rows = []
    for b in benches:
        sub = df[df["benchmark"] == b].sort_values("cores")
        if not sub.empty:
            last = sub.iloc[-1]
            end_rows.append((b, int(last["cores"]), float(last["speedup"]), float(last["efficiency"])))
    if end_rows:
        sep_s = max_speedup * (0.040 if len(benches) > 10 else 0.055)
        placed_y = _nudge_vertical_positions(
            [r[2] for r in end_rows], sep_s, 0.3, max_speedup * 1.04
        )
        for (b, c_end, sp, _), py in zip(end_rows, placed_y):
            ax_s.text(
                c_end + max_k * 0.025,
                py,
                f"{sp:.2f}x",
                va="center",
                ha="left",
                fontsize=8.2,
                fontweight="bold",
                color=b_palette[b],
                bbox=PILL_BBOX,
                zorder=9,
            )

    # Panel 2: Parallel Efficiency (%)
    ax_e.axhline(100.0, linestyle="--", color="#94A3B8", linewidth=1.25, zorder=2, label="100% Ideal")
    sns.lineplot(
        data=df,
        x="cores",
        y="efficiency",
        hue="benchmark",
        hue_order=benches,
        palette=b_palette,
        marker="o",
        linewidth=2.1,
        markersize=6.2,
        ax=ax_e,
        legend=False,
        zorder=4,
    )
    eff_max = max(112.0, float(df["efficiency"].max()) * 1.12)
    ax_e.set_ylim(0.0, eff_max)
    ax_e.set_xticks(core_ticks)
    ax_e.set_xlabel("Pinned Physical Cores / ZED_THREADS (k)")
    ax_e.set_ylabel("Parallel Efficiency (Speedup / k, %)")
    ax_e.set_title("Parallel Scaling Efficiency", pad=8)
    ax_e.yaxis.set_major_formatter(mticker.FuncFormatter(lambda v, _: f"{v:.0f}%"))

    if end_rows:
        sep_e = eff_max * (0.040 if len(benches) > 10 else 0.055)
        placed_e = _nudge_vertical_positions(
            [r[3] for r in end_rows], sep_e, 3.0, eff_max * 0.96
        )
        for (b, c_end, _, eff), py in zip(end_rows, placed_e):
            ax_e.text(
                c_end + max_k * 0.025,
                py,
                f"{eff:.0f}%",
                va="center",
                ha="left",
                fontsize=8.2,
                fontweight="bold",
                color=b_palette[b],
                bbox=PILL_BBOX,
                zorder=9,
            )

    lang_lbl = str(scaling_data.get("lang", scaling_data.get("metadata", {}).get("language", "Zed"))).upper()
    fig.suptitle(
        f"{lang_lbl} 1-to-{max_k} Physical-Core Scaling (Pinned SMT-Free, ZED_THREADS = k)",
        fontsize=12.6,
        fontweight="bold",
        y=1.02,
    )
    sns.despine(fig=fig)
    fig.tight_layout()
    if handles_s:
        ncol_leg = min(5, max(3, (len(labels_s) + 3) // 4))
        fig.legend(
            handles_s,
            labels_s,
            title="Workload",
            loc="upper center",
            bbox_to_anchor=(0.5, -0.02),
            ncol=ncol_leg,
            frameon=True,
            fontsize=8.2,
        )

    return _save_fig(fig, out_dir, "scaling_1to16", formats or ["png", "svg"])


def plot_geomean_summary(
    data: dict[str, Any], out_dir: Path, formats: list[str] | None = None
) -> list[Path]:
    """Two-panel overall geometric mean summary across all benchmarks (Wall Time & Retired Insns vs C)."""
    benches = _get_benches_map(data)
    wall_by_lang: dict[str, list[float]] = {l: [] for l in LANG_ORDER}
    insn_by_lang: dict[str, list[float]] = {l: [] for l in LANG_ORDER}
    n_benches = 0

    for _bname, bdata in benches.items():
        langs = _get_langs_map(bdata)
        if "c" not in langs:
            continue
        c_wall = _get_cold_ms(langs["c"])
        c_insns = (langs["c"].get("pmu") or {}).get("instructions")
        if c_wall <= 0:
            continue
        n_benches += 1
        for lang in LANG_ORDER:
            if lang not in langs:
                continue
            r = langs[lang]
            w = _get_cold_ms(r)
            if w > 0:
                wall_by_lang[lang].append(w / c_wall)
            iv = (r.get("pmu") or {}).get("instructions")
            if iv and c_insns:
                insn_by_lang[lang].append(float(iv) / float(c_insns))

    rows: list[dict[str, Any]] = []
    for lang in LANG_ORDER:
        gm_w = geomean(wall_by_lang[lang])
        gm_i = geomean(insn_by_lang[lang])
        if gm_w is None:
            continue
        rows.append(
            {
                "lang_key": lang,
                "language": LANG_DISPLAY[lang],
                "gm_wall": gm_w,
                "gm_insns": gm_i if gm_i is not None else np.nan,
                "n_wall": len(wall_by_lang[lang]),
                "n_insns": len(insn_by_lang[lang]),
            }
        )

    df = pd.DataFrame(rows)
    if df.empty:
        raise ValueError("No benchmark records available for geomean summary chart.")

    df = df.sort_values("gm_wall", ascending=True).reset_index(drop=True)
    order = df["language"].tolist()

    fig, (ax_w, ax_i) = plt.subplots(1, 2, figsize=(13.2, 5.4), sharey=True)

    # Panel 1: Overall Geometric Mean Wall-Clock Ratio vs C
    sns.barplot(
        data=df,
        y="language",
        x="gm_wall",
        hue="language",
        order=order,
        hue_order=order,
        palette=PALETTE,
        dodge=False,
        legend=False,
        ax=ax_w,
        edgecolor="#1E293B",
        linewidth=0.65,
        zorder=3,
    )
    ax_w.set_xscale("log")
    w_min = float(df["gm_wall"].min())
    w_max = float(df["gm_wall"].max())
    ax_w.set_xlim(min(0.45, w_min * 0.65), max(14.0, w_max * 4.5))
    ax_w.axvline(1.0, color=PALETTE["C (GCC -O3)"], linestyle="--", linewidth=1.35, zorder=2)
    ax_w.xaxis.set_major_formatter(mticker.FuncFormatter(lambda v, _: f"{v:g}x"))
    ax_w.set_xlabel("Geometric Mean Wall Time / C Wall Time [log]")
    ax_w.set_ylabel("")
    ax_w.set_title(f"Cold Wall-Clock Geomean ({n_benches} Benchmarks)", pad=8)

    heterogeneous_n = len(set(df["n_wall"].tolist())) > 1
    for patch, (_, row) in zip(ax_w.patches, df.iterrows()):
        val = float(row["gm_wall"])
        is_zed = row["lang_key"] == "zed"
        if is_zed:
            patch.set_edgecolor(ZED_EDGE)
            patch.set_linewidth(1.7)
            patch.set_zorder(4)
        n_note = f" (n={int(row['n_wall'])})" if heterogeneous_n else ""
        ax_w.annotate(
            f"{fmt_ratio(val)} C{n_note}",
            xy=(val, patch.get_y() + patch.get_height() / 2.0),
            xytext=(6, 0),
            textcoords="offset points",
            ha="left",
            va="center",
            fontsize=8.6,
            fontweight="bold" if is_zed else "normal",
            color=ZED_TEXT if is_zed else MUTED_TEXT,
            bbox=PILL_BBOX,
            zorder=10,
        )

    # Panel 2: Overall Geometric Mean Retired Instructions Ratio vs C
    df_i = df.dropna(subset=["gm_insns"])
    if not df_i.empty:
        sns.barplot(
            data=df_i,
            y="language",
            x="gm_insns",
            hue="language",
            order=order,
            hue_order=order,
            palette=PALETTE,
            dodge=False,
            legend=False,
            ax=ax_i,
            edgecolor="#1E293B",
            linewidth=0.65,
            zorder=3,
        )
        ax_i.set_xscale("log")
        i_min = float(df_i["gm_insns"].min())
        i_max = float(df_i["gm_insns"].max())
        ax_i.set_xlim(min(0.45, i_min * 0.65), max(14.0, i_max * 4.5))
        ax_i.axvline(1.0, color=PALETTE["C (GCC -O3)"], linestyle="--", linewidth=1.35, zorder=2)
        ax_i.xaxis.set_major_formatter(mticker.FuncFormatter(lambda v, _: f"{v:g}x"))
        # Map language -> (gm_insns, n_insns) for exact patch annotation
        insns_map = dict(zip(df_i["language"], df_i["gm_insns"]))
        n_insns_map = dict(zip(df_i["language"], df_i["n_insns"]))
        heterogeneous_n_i = len(set(df_i["n_insns"].tolist())) > 1
        for patch, lang_lbl in zip(ax_i.patches, order):
            val = insns_map.get(lang_lbl)
            if val is None or not np.isfinite(val):
                continue
            is_zed = lang_lbl == "Zed"
            if is_zed:
                patch.set_edgecolor(ZED_EDGE)
                patch.set_linewidth(1.7)
                patch.set_zorder(4)
            ni_note = f" (n={int(n_insns_map[lang_lbl])})" if heterogeneous_n_i else ""
            ax_i.annotate(
                f"{fmt_ratio(float(val))} C{ni_note}",
                xy=(float(val), patch.get_y() + patch.get_height() / 2.0),
                xytext=(6, 0),
                textcoords="offset points",
                ha="left",
                va="center",
                fontsize=8.6,
                fontweight="bold" if is_zed else "normal",
                color=ZED_TEXT if is_zed else MUTED_TEXT,
                bbox=PILL_BBOX,
                zorder=10,
            )
    else:
        ax_i.text(0.5, 0.5, "PMU instruction counts unavailable", ha="center", va="center", transform=ax_i.transAxes)

    ax_i.set_xlabel("Geometric Mean Retired Insns / C Insns [log]")
    ax_i.set_ylabel("")
    ax_i.set_title("Hardware-PMU Retired Instructions Geomean", pad=8)

    fig.suptitle(
        f"Overall Geometric Mean Across All {n_benches} Benchmarks (1.0x = GCC -O3 C Parity, Lower is Better)",
        fontsize=12.4,
        fontweight="bold",
        y=1.02,
    )
    sns.despine(fig=fig)
    fig.tight_layout()
    return _save_fig(fig, out_dir, "geomean_summary", formats or ["png", "svg"])



def _reject_non_finite(token: str) -> Any:
    raise ValueError(f"Non-finite JSON constant not permitted: {token!r}")


def _load_strict_json(path: Path) -> Any:
    return json.loads(path.read_text(encoding="utf-8"), parse_constant=_reject_non_finite)


def main() -> int:
    parser = argparse.ArgumentParser(description="Generate Seaborn benchmark charts.")
    parser.add_argument(
        "--bench-json", "--input", dest="input", type=Path, default=None,
        help="Path to bench_full.json (default: results/bench_full.json)",
    )
    parser.add_argument(
        "--scaling-json", "--scaling", dest="scaling", type=Path, default=None,
        help="Path to scaling_1to16.json (default: results/scaling_1to16.json)",
    )
    parser.add_argument("--out-dir", type=Path, default=ROOT / "charts")
    parser.add_argument("--formats", default="png,svg", help="Comma-separated output formats (default: png,svg)")
    args = parser.parse_args()
    formats = _parse_formats(args.formats)

    explicit_input = args.input is not None
    explicit_scaling = args.scaling is not None
    input_path = args.input if explicit_input else (ROOT / "results" / "bench_full.json")
    scaling_path = args.scaling if explicit_scaling else (ROOT / "results" / "scaling_1to16.json")

    if explicit_input and not input_path.is_file():
        raise FileNotFoundError(f"Benchmark input JSON not found: {input_path}")
    if explicit_scaling and not scaling_path.is_file():
        raise FileNotFoundError(f"Scaling input JSON not found: {scaling_path}")

    configure_theme()
    args.out_dir.mkdir(parents=True, exist_ok=True)
    generated: list[Path] = []

    if input_path.is_file():
        data = _load_strict_json(input_path)
        generated.extend(plot_overview_vs_c(data, args.out_dir, formats))
        generated.extend(plot_geomean_summary(data, args.out_dir, formats))
        for bname, bdata in _get_benches_map(data).items():
            generated.extend(plot_single_benchmark(bname, bdata, args.out_dir, formats))
        generated.extend(plot_binary_sizes(data, args.out_dir, formats))
    else:
        print(f"note: {input_path} not found; skipping cross-language charts")

    if scaling_path.is_file():
        scaling_data = _load_strict_json(scaling_path)
        generated.extend(plot_scaling_1to16(scaling_data, args.out_dir, formats))
    else:
        print(f"note: {scaling_path} not found; skipping scaling_1to16 chart")

    if not generated:
        raise ValueError("No charts were generated; provide a valid --input or --scaling JSON.")

    for path in generated:
        print(f"wrote {path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
