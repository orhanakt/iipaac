#!/usr/bin/env python3
"""
plot_results.py - Charts for the report, drawn from the CSV files that
`imgproc --experiment` writes. The C program does all processing and
measuring; this script only visualises its output (external tools for charts
are allowed by the project specification).

Usage (from the project root):
    python tools/plot_results.py                 # reads results/, writes results/plots/
    python tools/plot_results.py RESULTS_DIR [OUT_DIR]

Requires: matplotlib (numpy and Pillow come with it).

Figures
    1_psnr_vs_density.png      noise removal: PSNR per image (mean +- sd over seeds)
    2_edge_mse_vs_density.png  detail preservation: MSE on edge pixels
    3_tradeoff.png             noise left in flat regions vs. detail lost at edges
    4_time.png                 processing time per configuration
    5_hypotheses.png           paired differences with 95% confidence intervals
    6_visual_comparison.png    clean / noisy / filtered images at 20% noise
    7_canny_thresholds.png     Canny with different threshold settings
"""
import csv
import math
import os
import sys

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402
from matplotlib.lines import Line2D  # noqa: E402
from PIL import Image  # noqa: E402

# ---------------------------------------------------------------- style
# Categorical slots 1-3 of the validated reference palette (all-pairs safe).
# Identity is never colour alone: every filter also has its own marker, and
# the neighbourhood size is encoded by line style (solid 3x3, dashed 5x5).
SURFACE = "#fcfcfb"
TEXT = "#0b0b0b"
TEXT2 = "#52514e"
GRID = "#e4e3df"
NEUTRAL = "#8a8985"
FILTERS = ["mean", "median", "gaussian"]
COLOR = {"mean": "#2a78d6", "median": "#eb6834", "gaussian": "#1baf7a"}
MARKER = {"mean": "o", "median": "s", "gaussian": "^"}
LINESTYLE = {3: "-", 5: "--"}

plt.rcParams.update({
    "figure.facecolor": SURFACE,
    "axes.facecolor": SURFACE,
    "savefig.facecolor": SURFACE,
    "font.size": 9,
    "text.color": TEXT,
    "axes.labelcolor": TEXT2,
    "axes.edgecolor": GRID,
    "axes.titlesize": 10,
    "axes.titleweight": "bold",
    "xtick.color": TEXT2,
    "ytick.color": TEXT2,
    "axes.grid": True,
    "grid.color": GRID,
    "grid.linewidth": 0.6,
    "axes.spines.top": False,
    "axes.spines.right": False,
    "legend.frameon": False,
})


# ---------------------------------------------------------------- data
def num(text):
    if text in ("NA", "", None):
        return None
    if text == "inf":
        return float("inf")
    return float(text)


def read_csv(path):
    with open(path, newline="", encoding="utf-8") as f:
        rows = [r for r in csv.reader(f) if r and not r[0].startswith("#")]
    header, body = rows[0], rows[1:]
    return [dict(zip(header, r)) for r in body]


def load_summary(results):
    data = {}
    images = []
    for r in read_csv(os.path.join(results, "experiment_summary.csv")):
        img = r["image"]
        if img not in images:
            images.append(img)
        key = (img, r["filter"], int(r["k"]))
        data.setdefault(key, []).append({
            "density": float(r["density"]) * 100.0,
            "psnr": num(r["psnr_mean"]), "psnr_sd": num(r["psnr_sd"]),
            "edge": num(r["mse_edge_mean"]), "edge_sd": num(r["mse_edge_sd"]),
            "flat": num(r["mse_flat_mean"]), "flat_sd": num(r["mse_flat_sd"]),
            "time": num(r["time_ms_mean"]), "time_sd": num(r["time_ms_sd"]),
            "n": int(r["n"]),
        })
    sizes = sorted({k for (_, f, k) in data if f != "none"})
    return data, images, sizes


def series(data, img, flt, k, field):
    pts = data.get((img, flt, k), [])
    pts = [p for p in pts if p[field] is not None and math.isfinite(p[field])]
    xs = [p["density"] for p in pts]
    ys = [p[field] for p in pts if p[field] is not None]
    es = [p[field + "_sd"] or 0.0 for p in pts if p[field] is not None]
    return xs, ys, es


def legend_handles(sizes, with_noisy=True):
    h = [Line2D([], [], color=COLOR[f], marker=MARKER[f], linestyle="-", linewidth=1.6,
                markersize=6, label=f) for f in FILTERS]
    h += [Line2D([], [], color=TEXT2, linestyle=LINESTYLE.get(k, ":"), linewidth=1.6,
                 label=f"{k}x{k}") for k in sizes]
    if with_noisy:
        h.append(Line2D([], [], color=NEUTRAL, linestyle=":", linewidth=1.4, label="noisy (no filter)"))
    return h


def density_axes(ax, xs):
    ax.set_xticks(xs)
    ax.set_xticklabels([f"{x:.0f}%" for x in xs])
    ax.set_xlabel("noise density")


# ---------------------------------------------------------------- figures
def fig_metric_vs_density(data, images, sizes, field, ylabel, title, fname, out,
                          skip_without=None, log=False):
    panels = [i for i in images if i != "ALL"] + ["ALL"]
    if skip_without:
        panels = [p for p in panels if series(data, p, "median", sizes[0], field)[0]]
    if not panels:
        return None
    fig, axes = plt.subplots(1, len(panels), figsize=(3.1 * len(panels), 3.3), sharey=True)
    if len(panels) == 1:
        axes = [axes]
    for ax, img in zip(axes, panels):
        xs, ys, _ = series(data, img, "none", 0, field)
        if xs:
            ax.plot(xs, ys, color=NEUTRAL, linestyle=":", linewidth=1.4)
        for flt in FILTERS:
            for k in sizes:
                xs, ys, es = series(data, img, flt, k, field)
                if not xs:
                    continue
                ax.errorbar(xs, ys, yerr=es, color=COLOR[flt], marker=MARKER[flt], markersize=5,
                            linestyle=LINESTYLE.get(k, ":"), linewidth=1.6, capsize=2.5,
                            elinewidth=0.9, markeredgecolor=SURFACE, markeredgewidth=0.8)
        ax.set_title("all images" if img == "ALL" else img)
        density_axes(ax, sorted({p["density"] for p in data.get((img, "median", sizes[0]), [])}))
        if log:
            ax.set_yscale("log")
    axes[0].set_ylabel(ylabel)
    fig.tight_layout(rect=(0, 0.03, 1, 0.84))
    fig.suptitle(title, y=0.99, fontsize=11, fontweight="bold")
    fig.legend(handles=legend_handles(sizes), loc="upper center", ncol=6, bbox_to_anchor=(0.5, 0.93))
    fig.text(0.5, 0.0, "points: mean over noise seeds (per image) or over images and seeds (all images); "
             "bars: ± 1 standard deviation", ha="center", color=TEXT2, fontsize=8)
    path = os.path.join(out, fname)
    fig.savefig(path, dpi=160, bbox_inches="tight")
    plt.close(fig)
    return path


def fig_tradeoff(data, images, sizes, out):
    """Noise left in flat regions (x) vs. detail lost at edges (y), per density.
    Both coordinates are averaged over the SAME images: those that have edge pixels."""
    with_edges = [i for i in images if i != "ALL" and series(data, i, "median", sizes[0], "edge")[0]]
    if not with_edges:
        return None
    densities = sorted({p["density"] for p in data.get(("ALL", "median", sizes[0]), [])})

    def avg(flt, k, d, field):
        vals = [p[field] for i in with_edges for p in data.get((i, flt, k), [])
                if p["density"] == d and p[field] is not None]
        return sum(vals) / len(vals) if vals else None
    fig, axes = plt.subplots(1, len(densities), figsize=(3.4 * len(densities), 3.4))
    if len(densities) == 1:
        axes = [axes]
    for ax, d in zip(axes, densities):
        for flt in FILTERS:
            for k in sizes:
                fx, ey = avg(flt, k, d, "flat"), avg(flt, k, d, "edge")
                if fx is None or ey is None:
                    continue
                filled = k == sizes[0]
                ax.plot(fx, ey, marker=MARKER[flt], markersize=9, linestyle="none",
                        color=COLOR[flt], markerfacecolor=COLOR[flt] if filled else SURFACE,
                        markeredgewidth=1.6)
                ax.annotate(f"{flt} {k}x{k}", (fx, ey), textcoords="offset points",
                            xytext=(7, 3), fontsize=7, color=TEXT2)
        ax.margins(x=0.25, y=0.12)
        ax.set_title(f"{d:.0f}% noise")
        ax.set_xlabel("flat-region MSE (noise left)")
    axes[0].set_ylabel("edge-region MSE (detail lost)")
    handles = [Line2D([], [], color=COLOR[f], marker=MARKER[f], linestyle="none", markersize=7,
                      label=f) for f in FILTERS]
    handles += [Line2D([], [], color=TEXT2, marker="o", linestyle="none", markersize=7,
                       markerfacecolor=TEXT2 if k == sizes[0] else SURFACE, label=f"{k}x{k}")
                for k in sizes]
    fig.tight_layout(rect=(0, 0, 1, 0.84))
    fig.suptitle("Trade-off: noise removal vs. detail preservation (lower-left is better)",
                 y=0.99, fontsize=11, fontweight="bold")
    fig.legend(handles=handles, loc="upper center", ncol=5, bbox_to_anchor=(0.5, 0.93))
    fig.text(0.5, -0.02, "mean over the images that contain edge pixels (" + ", ".join(with_edges) +
             ") and all seeds", ha="center", color=TEXT2, fontsize=8)
    path = os.path.join(out, "3_tradeoff.png")
    fig.savefig(path, dpi=160, bbox_inches="tight")
    plt.close(fig)
    return path


def fig_time(data, sizes, out):
    labels, values, errors, colors = [], [], [], []
    for flt in FILTERS:
        for k in sizes:
            pts = data.get(("ALL", flt, k), [])
            if not pts:
                continue
            labels.append(f"{flt} {k}x{k}")
            values.append(sum(p["time"] for p in pts) / len(pts))
            errors.append(max(p["time_sd"] or 0.0 for p in pts))
            colors.append(COLOR[flt])
    fig, ax = plt.subplots(figsize=(6.2, 0.42 * len(labels) + 1.0))
    ypos = list(range(len(labels)))[::-1]
    bars = ax.barh(ypos, values, xerr=errors, color=colors, height=0.62,
                   error_kw={"elinewidth": 0.9, "capsize": 2.5, "ecolor": TEXT2})
    right = max(v + e for v, e in zip(values, errors))
    for b, v, e in zip(bars, values, errors):
        ax.text(v + e + right * 0.02, b.get_y() + b.get_height() / 2,
                f"{v:.2f} ms", va="center", fontsize=8, color=TEXT)
    ax.set_yticks(ypos)
    ax.set_yticklabels(labels)
    ax.grid(axis="y", visible=False)
    ax.set_xlabel("processing time per 256x256 image (ms)")
    ax.set_xlim(0, right * 1.18)
    ax.set_title("Processing time (mean over all images, densities and seeds; bars: ± 1 sd)")
    fig.tight_layout()
    path = os.path.join(out, "4_time.png")
    fig.savefig(path, dpi=160, bbox_inches="tight")
    plt.close(fig)
    return path


def fig_hypotheses(results, out):
    rows = read_csv(os.path.join(results, "experiment_hypotheses.csv"))
    groups = [("PSNR difference (dB)", [r for r in rows if r["id"] in ("H1", "H2")]),
              ("edge-region MSE difference (gray levels²)", [r for r in rows if r["id"] == "H3"])]
    heights = [max(len(g[1]), 1) for g in groups]
    fig, axes = plt.subplots(2, 1, figsize=(7.2, 0.33 * sum(heights) + 2.2),
                             gridspec_kw={"height_ratios": heights})
    for ax, (xlabel, rs) in zip(axes, groups):
        rs = [r for r in rs if r["mean_diff"] != "NA"]
        if not rs:
            ax.text(0.5, 0.5, "Insufficient finite pairs", ha="center", va="center")
            ax.set_axis_off()
            continue
        ypos = list(range(len(rs)))[::-1]
        for y, r in zip(ypos, rs):
            mean, lo, hi = float(r["mean_diff"]), float(r["ci95_low"]), float(r["ci95_high"])
            verdict = r["verdict"]
            color = TEXT if verdict == "supported" else (NEUTRAL if verdict.startswith("no prediction")
                                                          or verdict == "inconclusive" else "#e34948")
            ax.plot([lo, hi], [y, y], color=color, linewidth=1.8)
            ax.plot(mean, y, marker="D", markersize=6, color=color, markeredgecolor=SURFACE)
            ax.annotate(verdict, (hi, y), textcoords="offset points", xytext=(6, -3), fontsize=7,
                        color=TEXT2)
        ax.axvline(0, color=TEXT2, linewidth=0.9)
        ax.set_yticks(ypos)
        ax.set_yticklabels([f'{r["id"]}  {r["comparison"]}  @{float(r["density"]) * 100:.0f}%' for r in rs],
                           fontsize=8)
        ax.grid(axis="y", visible=False)
        ax.set_xlabel(xlabel)
        lo_all = min(float(r["ci95_low"]) for r in rs)
        hi_all = max(float(r["ci95_high"]) for r in rs)
        span = hi_all - min(lo_all, 0)
        ax.set_xlim(min(lo_all, 0) - 0.05 * span, hi_all + 0.32 * span)
    axes[0].set_title("Hypothesis tests: paired difference A - B on the same noisy images (mean, 95% CI)")
    fig.tight_layout()
    path = os.path.join(out, "5_hypotheses.png")
    fig.savefig(path, dpi=160, bbox_inches="tight")
    plt.close(fig)
    return path


def image_grid(paths, titles, rows, cols, title, fname, out, cell=2.0):
    fig, axes = plt.subplots(rows, cols, figsize=(cell * cols, cell * rows * 1.15 + 0.6))
    axes = axes.ravel() if hasattr(axes, "ravel") else [axes]
    for ax, p, t in zip(axes, paths, titles):
        ax.axis("off")
        if p and os.path.exists(p):
            img = Image.open(p).convert("L")
            ax.imshow(img, cmap="gray", vmin=0, vmax=255, interpolation="nearest")
        else:
            ax.text(0.5, 0.5, "missing", ha="center", va="center", color=TEXT2)
        ax.set_title(t, fontsize=8, fontweight="normal")
    for ax in axes[len(paths):]:
        ax.axis("off")
    fig.suptitle(title, fontsize=11, fontweight="bold")
    fig.tight_layout()
    path = os.path.join(out, fname)
    fig.savefig(path, dpi=160, bbox_inches="tight")
    plt.close(fig)
    return path


def fig_visual(results, images, out, density=20):
    imgdir = os.path.join(results, "images")
    names = [i for i in images if i != "ALL"]
    cols = [("clean", "{n}_clean"), (f"noisy {density}%", "{n}_noisy_{d:02d}"),
            ("mean 3x3", "{n}_mean3_{d:02d}"), ("median 3x3", "{n}_median3_{d:02d}"),
            ("mean 5x5", "{n}_mean5_{d:02d}"), ("median 5x5", "{n}_median5_{d:02d}")]
    paths, titles = [], []
    for n in names:
        for label, pattern in cols:
            paths.append(os.path.join(imgdir, pattern.format(n=n, d=density) + ".bmp"))
            titles.append(f"{n}: {label}")
    return image_grid(paths, titles, len(names), len(cols),
                      f"Representative results at {density}% salt-and-pepper noise (seed index 0)",
                      "6_visual_comparison.png", out)


def fig_canny(results, out):
    cdir = os.path.join(results, "canny")
    path = os.path.join(cdir, "canny_settings.csv")
    if not os.path.exists(path):
        return None
    rows = read_csv(path)
    base = rows[0]["image"]
    paths = [os.path.join(cdir, f"{base}_input.bmp")]
    titles = ["input"]
    for r in rows:
        paths.append(os.path.join(cdir, r["output"] + ".bmp"))
        titles.append(f'σ={float(r["sigma"]):.1f}, low={float(r["low"]):.0f}, high={float(r["high"]):.0f}\n'
                      f'{float(r["edge_percent"]):.1f}% edge pixels')
    return image_grid(paths, titles, 1, len(paths), "Canny edge detection with different settings",
                      "7_canny_thresholds.png", out, cell=2.4)


def main():
    results = sys.argv[1] if len(sys.argv) > 1 else "results"
    out = sys.argv[2] if len(sys.argv) > 2 else os.path.join(results, "plots")
    if not os.path.exists(os.path.join(results, "experiment_summary.csv")):
        sys.exit(f"error: {results}/experiment_summary.csv not found - run 'imgproc --experiment {results}' first")
    os.makedirs(out, exist_ok=True)
    data, images, sizes = load_summary(results)
    written = [
        fig_metric_vs_density(data, images, sizes, "psnr", "PSNR (dB, higher is better)",
                              "Noise removal: PSNR against the clean image",
                              "1_psnr_vs_density.png", out),
        fig_metric_vs_density(data, images, sizes, "edge", "edge-region MSE (lower is better, log)",
                              "Detail preservation: error on the edge pixels of the clean image",
                              "2_edge_mse_vs_density.png", out, skip_without=True, log=True),
        fig_tradeoff(data, images, sizes, out),
        fig_time(data, sizes, out),
        fig_hypotheses(results, out),
        fig_visual(results, images, out),
        fig_canny(results, out),
    ]
    for w in written:
        if w:
            print("wrote", w)


if __name__ == "__main__":
    main()
