"""Figures for decision point DP4: adaptive against fixed modulation, EPA, 70 Hz. Needs matplotlib.

Usage: python -m ofdmlab.phase3.plot_dp4 DEFAULT_CONFIG RESULT_FOLDER
writes dp4_per, dp4_goodput and dp4_modulation, each as .png and .pdf
"""
import json
import os
import sys

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402

from .dp4_check import NAMES, load  # noqa: E402

INK, MUTED, GRID = "#191919", "#666666", "#e4e4e4"
STYLE = {"qpsk": ("#257de0", "o"), "16qam": ("#f47230", "s"), "64qam": ("#00b894", "^")}


def style_axis(ax, title, ylabel):
    ax.set_xlabel("Mean $E_s/N_0$ per data subcarrier (dB)")
    ax.set_ylabel(ylabel)
    ax.set_title(title, loc="left", fontsize=12, fontweight="bold")
    ax.grid(True, which="major", color=GRID, linewidth=0.8)
    ax.set_axisbelow(True)
    for side in ("top", "right"):
        ax.spines[side].set_visible(False)


def save(fig, folder, name):
    fig.tight_layout()
    for extension in (".png", ".pdf"):
        path = os.path.join(folder, name + extension)
        fig.savefig(path, dpi=200)
        print("written:", path)


def main():
    with open(sys.argv[1], encoding="utf-8") as f:
        default = json.load(f)
    folder = sys.argv[2]
    plt.rcParams.update({"font.size": 10, "text.color": INK, "axes.labelcolor": INK, "xtick.color": MUTED,
                         "ytick.color": MUTED, "axes.edgecolor": MUTED, "pdf.fonttype": 42})
    adaptive = load(default, folder, "curve_adaptive")
    fixed = {n: load(default, folder, "curve_" + n) for n in STYLE}
    snrs = sorted(adaptive)

    def curves(ax, value):
        for n, (color, marker) in STYLE.items():
            ax.plot(snrs, [value(fixed[n][s]) for s in snrs], color=color, marker=marker, linewidth=2, markersize=7,
                    markeredgecolor="white", markeredgewidth=1.2, label=NAMES[n] + ", fixed")
        ax.plot(snrs, [value(adaptive[s]) for s in snrs], color=INK, marker="D", linewidth=2, markersize=7,
                markeredgecolor="white", markeredgewidth=1.2, label="adaptive", zorder=4)

    fig, ax = plt.subplots(figsize=(7, 4.8))
    curves(ax, lambda r: r["per"])
    ax.axhline(0.10, color=MUTED, linewidth=1.2, linestyle="--")
    ax.text(0.2, 0.093, "target 10 %", color=MUTED, fontsize=9, va="top")
    ax.set_yscale("log")
    ax.set_ylim(0.01, 1.3)
    style_axis(ax, "Packet error rate: adaptive and fixed modulation (EPA, 70 Hz)", "Packet error rate")
    ax.legend(frameon=False, fontsize=9, loc="lower left")
    save(fig, folder, "dp4_per")

    fig, ax = plt.subplots(figsize=(7, 4.8))
    curves(ax, lambda r: r["goodput_bps"] / 1e6)
    ax.set_ylim(bottom=0)
    style_axis(ax, "Goodput: adaptive and fixed modulation (EPA, 70 Hz)", "Goodput (Mb/s)")
    ax.legend(frameon=False, fontsize=9, loc="upper left")
    save(fig, folder, "dp4_goodput")

    fig, ax = plt.subplots(figsize=(7, 4.2))
    bottom = [0.0] * len(snrs)
    for n, key in (("qpsk", "frames_qpsk"), ("16qam", "frames_16qam"), ("64qam", "frames_64qam")):
        share = [100 * adaptive[s][key] / adaptive[s]["frames"] for s in snrs]
        ax.bar(snrs, share, width=2.2, bottom=bottom, color=STYLE[n][0], edgecolor="white", linewidth=1.5, label=NAMES[n])
        bottom = [a + b for a, b in zip(bottom, share)]
    ax.set_xticks(snrs)
    style_axis(ax, "Modulation chosen by the adaptive link (EPA, 70 Hz)", "Share of the frames (%)")
    ax.grid(False, axis="x")
    ax.legend(frameon=False, fontsize=9, loc="upper center", bbox_to_anchor=(0.5, -0.16), ncol=3)
    save(fig, folder, "dp4_modulation")


if __name__ == "__main__":
    main()
