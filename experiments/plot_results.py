#!/usr/bin/env python3
"""Plots the benchmark CSV written by mapx_bench. Plotting only: no algorithm runs in Python.

Usage: python3 experiments/plot_results.py [results/performance.csv] [results/plots]
"""
import sys
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np
import pandas as pd

csv = Path(sys.argv[1] if len(sys.argv) > 1 else "results/performance.csv")
out = Path(sys.argv[2] if len(sys.argv) > 2 else "results/plots")
out.mkdir(parents=True, exist_ok=True)

df = pd.read_csv(csv)
families = list(dict.fromkeys(df["family"]))
algos = ["dijkstra", "astar", "bellman_ford"]
labels = {"dijkstra": "Dijkstra", "astar": "A*", "bellman_ford": "Bellman-Ford"}
styles = {"dijkstra": ("tab:blue", "o"), "astar": ("tab:green", "s"), "bellman_ford": ("tab:red", "^")}
titles = {"random": "Random graphs", "grid": "Grid graphs", "road_like": "Road-like sparse graphs"}


def panel_plot(ycol, ylabel, fname, title, scale=1.0, yerr=None, graph_line=False, logy=True):
    fig, axes = plt.subplots(1, len(families), figsize=(5.2 * len(families), 4.4), sharey=True)
    axes = np.atleast_1d(axes)
    for ax, fam in zip(axes, families):
        for a in algos:
            sub = df[(df.family == fam) & (df.algorithm == a)].sort_values("vertices")
            color, marker = styles[a]
            err = sub[yerr] * scale if yerr else None
            ax.errorbar(sub["vertices"], sub[ycol] * scale, yerr=err, label=labels[a], color=color,
                        marker=marker, capsize=3, linewidth=1.6, markersize=5)
        if graph_line:
            sub = df[(df.family == fam) & (df.algorithm == "dijkstra")].sort_values("vertices")
            ax.plot(sub["vertices"], sub["graph_bytes"] * scale, "k--", label="Graph (adjacency list)")
        ax.set_xscale("log")
        if logy:
            ax.set_yscale("log")
        ax.set_title(titles.get(fam, fam))
        ax.set_xlabel("Number of vertices (V)")
        ax.grid(True, which="both", alpha=0.3)
    axes[0].set_ylabel(ylabel)
    axes[-1].legend(loc="upper left", fontsize=9)
    fig.suptitle(title)
    fig.tight_layout()
    fig.savefig(out / fname, dpi=150)
    plt.close(fig)


panel_plot("mean_ms", "Mean query time (ms, error bars = 1 std. dev.)", "time_vs_size.png",
           "Execution time vs graph size (random queries per point)", yerr="std_ms")
panel_plot("mean_algo_bytes", "Working memory (KiB, log scale)", "memory_vs_size.png",
           "Memory usage vs graph size (algorithm working set; dashed = the graph itself)",
           scale=1 / 1024, graph_line=True)
panel_plot("mean_nodes_expanded", "Mean vertices expanded per query", "search_effort_vs_size.png",
           "Search effort vs graph size (Bellman-Ford counts vertex scans over all passes)")

# Empirical scaling exponents: slope of log(y) vs log(V). Compare with the theory in docs/algorithm_analysis.md.
rows = []
for fam in families:
    for a in algos:
        sub = df[(df.family == fam) & (df.algorithm == a)].sort_values("vertices")
        if len(sub) < 3:
            continue
        x = np.log(sub["vertices"].to_numpy(dtype=float))
        for col in ("mean_ms", "mean_algo_bytes", "mean_nodes_expanded"):
            y = np.log(sub[col].to_numpy(dtype=float))
            slope, intercept = np.polyfit(x, y, 1)
            pred = slope * x + intercept
            r2 = 1 - ((y - pred) ** 2).sum() / max(((y - y.mean()) ** 2).sum(), 1e-12)
            rows.append({"family": fam, "algorithm": a, "quantity": col, "exponent": round(slope, 3), "r2": round(r2, 3)})
exp = pd.DataFrame(rows)
exp.to_csv(csv.parent / "scaling_exponents.csv", index=False)
print(exp.to_string(index=False))
print(f"Plots written to {out}/")
