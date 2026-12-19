#!/usr/bin/env python3
"""experiments/e4_plot.py - Figures 4 and 5 of the report from results/e4_bench.csv."""
import csv
import os
from collections import defaultdict

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

HERE = os.path.dirname(os.path.abspath(__file__))
CSV = os.path.join(HERE, "results", "e4_bench.csv")
CHARTS = os.path.join(HERE, "..", "doc", "charts")
ORDER = ["A", "B128", "B1024", "B8192", "B65536", "C", "D128", "D1024", "D8192", "D65536"]


def load():
    sums = defaultdict(lambda: [0.0, 0.0, 0.0, 0])
    with open(CSV, newline="") as f:
        rows = csv.reader(line for line in f if not line.startswith("#"))
        next(rows)  # header
        for method, buf, _run, copies, real, user, sys_, _cmp in rows:
            name = method if method in ("A", "C") else method + buf
            n = int(copies)  # times are for all copies of the run
            s = sums[name]
            s[0] += float(real) / n
            s[1] += float(user) / n
            s[2] += float(sys_) / n
            s[3] += 1
    return {k: (v[0] / v[3], v[1] / v[3], v[2] / v[3]) for k, v in sums.items()}


def main():
    m = load()
    os.makedirs(CHARTS, exist_ok=True)
    sizes = [128, 1024, 8192, 65536]

    # Figure 4: real time vs buffer size, B and D as lines, A and C as references
    fig, ax = plt.subplots(figsize=(5.5, 3.6))
    ax.plot(sizes, [m["B%d" % b][0] for b in sizes], "o-", label="B: read/write")
    ax.plot(sizes, [m["D%d" % b][0] for b in sizes], "s-", label="D: fread/fwrite")
    ax.axhline(m["A"][0], color="tab:red", linestyle="--", label="A: 1-byte read/write")
    ax.axhline(m["C"][0], color="tab:green", linestyle=":", label="C: fgetc/fputc")
    ax.set_xscale("log", base=2)
    ax.set_yscale("log")
    ax.set_xticks(sizes)
    ax.set_xticklabels(["128 B", "1 KiB", "8 KiB", "64 KiB"])
    ax.set_xlabel("buffer size (bytes, log scale)")
    ax.set_ylabel("real time (s, log scale)")
    ax.set_title("E4: copy time of a 20 MiB file")
    ax.grid(True, which="both", alpha=0.3)
    ax.legend(fontsize=8)
    fig.tight_layout()
    fig.savefig(os.path.join(CHARTS, "e4_real_vs_buffer.png"), dpi=150)

    # Figure 5: stacked user/sys time per copy. A is about 100 times slower than
    # the rest, so it gets its own panel with its own (linear) scale.
    fig, (ax_a, ax) = plt.subplots(1, 2, figsize=(5.5, 3.6),
                                   gridspec_kw={"width_ratios": [1, 6]})
    for axis, names in ((ax_a, ["A"]), (ax, [n for n in ORDER if n != "A"])):
        user = [m[n][1] for n in names]
        sys_ = [m[n][2] for n in names]
        axis.bar(names, user, color="tab:blue", label="user")
        axis.bar(names, sys_, bottom=user, color="tab:orange", label="sys")
        axis.tick_params(axis="x", rotation=45)
    ax_a.set_ylabel("CPU time per copy (s)")
    ax.set_xlabel("configuration (method + buffer bytes)")
    ax.legend(fontsize=8)
    fig.suptitle("E4: user vs sys time")
    fig.tight_layout()
    fig.savefig(os.path.join(CHARTS, "e4_user_sys.png"), dpi=150)
    print("written: doc/charts/e4_real_vs_buffer.png doc/charts/e4_user_sys.png")


if __name__ == "__main__":
    main()
