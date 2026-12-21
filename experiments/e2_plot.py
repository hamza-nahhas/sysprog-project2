#!/usr/bin/env python3
"""experiments/e2_plot.py - Figures 2 and 3 of the report from results/e2_traversal.csv."""
import csv
import os
from collections import defaultdict

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

HERE = os.path.dirname(os.path.abspath(__file__))
CSV = os.path.join(HERE, "results", "e2_traversal.csv")
CHARTS = os.path.join(HERE, "..", "doc", "charts")


def load():
    """{series: {x: [seconds per walk, one per run]}}; x = files or depth."""
    data = {"files": defaultdict(list), "depth": defaultdict(list)}
    with open(CSV, newline="") as f:
        for row in csv.DictReader(line for line in f if not line.startswith("#")):
            if row["series"] in data:  # the unreadable tree is not plotted
                x = int(row[row["series"]])
                data[row["series"]][x].append(float(row["real_s"]) / int(row["walks"]))
    return data


def plot(runs, name, title, xlabel):
    xs = sorted(runs)
    means = [sum(runs[x]) / len(runs[x]) for x in xs]
    # max(0, ...): three equal runs can give a mean that is off by a rounding error
    low = [max(0.0, m - min(runs[x])) for x, m in zip(xs, means)]
    high = [max(0.0, max(runs[x]) - m) for x, m in zip(xs, means)]
    fig, ax = plt.subplots(figsize=(5.5, 3.6))
    ax.errorbar(xs, means, yerr=[low, high], fmt="o-", capsize=4,
                label="mean of 3 runs (bars: min/max)")
    ax.set_xlim(left=0)
    ax.set_ylim(bottom=0)
    ax.set_xlabel(xlabel)
    ax.set_ylabel("real time per walk (s)")
    ax.set_title(title)
    ax.grid(True, alpha=0.3)
    ax.legend(fontsize=8, loc="upper left")
    fig.tight_layout()
    fig.savefig(os.path.join(CHARTS, name), dpi=150)
    plt.close(fig)


def main():
    data = load()
    os.makedirs(CHARTS, exist_ok=True)
    plot(data["files"], "e2_time_vs_files.png",
         "E2: mydu time vs number of files (depth 5)", "regular files in the tree")
    plot(data["depth"], "e2_time_vs_depth.png",
         "E2: mydu time vs depth (10 000 files)", "directory depth (levels)")
    print("written: doc/charts/e2_time_vs_files.png doc/charts/e2_time_vs_depth.png")


if __name__ == "__main__":
    main()
