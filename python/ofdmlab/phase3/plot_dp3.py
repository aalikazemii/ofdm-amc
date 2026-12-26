"""Figures for decision point DP3. Lines = theory, markers = C++ simulation. Needs matplotlib.

Usage: python -m ofdmlab.phase3.plot_dp3 RESULT_FOLDER      writes dp3_estimation.png/.pdf and dp3_ber.png/.pdf
"""
import csv
import os
import sys

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402

from ..estimation import fading_ber, fading_ber_ls, ls_error  # noqa: E402
from ..ofdm_tx import Layout  # noqa: E402
from .chain import profile_of  # noqa: E402

INK, MUTED, GRID = "#191919", "#666666", "#e4e4e4"
CASES = (("EPA", 8, "#257de0", "o", "EPA, pilot spacing 8"), ("EVA", 8, "#f47230", "s", "EVA, pilot spacing 8"),
         ("EVA", 4, "#00b894", "^", "EVA, pilot spacing 4"))


def rows(folder, name):
    with open(os.path.join(folder, name), encoding="ascii", newline="") as f:
        return list(csv.DictReader(f))


def draw(ax, x, theory, points, color, marker, label):
    ax.plot(x, theory, color=color, linewidth=2, zorder=2)
    ax.plot(*zip(*points), marker, color=color, markersize=7, markeredgecolor="white", markeredgewidth=1.2, zorder=3)
    ax.plot([], [], marker=marker, color=color, linewidth=2, markersize=7, markeredgecolor="white", label=label)


def finish(fig, ax, title, ylabel, path):
    ax.set_yscale("log")
    ax.set_xlabel("$E_s/N_0$ per data subcarrier (dB)")
    ax.set_ylabel(ylabel)
    ax.set_title(title, loc="left", fontsize=12, fontweight="bold")
    ax.grid(True, which="major", color=GRID, linewidth=0.8)
    ax.set_axisbelow(True)
    for side in ("top", "right"):
        ax.spines[side].set_visible(False)
    ax.legend(frameon=False, fontsize=9, title="line: theory, marker: C++ simulation", title_fontsize=9, loc="lower left")
    fig.tight_layout()
    for extension in (".png", ".pdf"):
        fig.savefig(path + extension, dpi=200)
        print("written:", path + extension)


def main():
    folder = sys.argv[1]
    plt.rcParams.update({"font.size": 10, "text.color": INK, "axes.labelcolor": INK, "xtick.color": MUTED,
                         "ytick.color": MUTED, "axes.edgecolor": MUTED, "pdf.fonttype": 42})
    x = [i / 4 for i in range(161)]
    mse = rows(folder, "estimation_mse.csv")
    fig, ax = plt.subplots(figsize=(7, 4.8))
    for profile, spacing, color, marker, label in CASES:
        layout = Layout(256, 200, 18, 14, spacing)
        points = [(float(r["snr_db"]), float(r["mse"])) for r in mse
                  if r["profile"] == profile and int(r["pilot_spacing"]) == spacing]
        draw(ax, x, [ls_error(layout, profile_of(profile), 10 ** (-s / 10)) for s in x], points, color, marker, label)
    finish(fig, ax, "Mean squared error of the LS channel estimate", "Mean squared error", os.path.join(folder, "dp3_estimation"))

    fig, ax = plt.subplots(figsize=(7, 4.8))
    ber = lambda *names: [(float(r["snr_db"]), float(r["ber"])) for n in names for r in rows(folder, n + ".csv")
                          if float(r["snr_db"]) % 5 == 0]
    files = {("EPA", 8): ("dp3_epa_ls_low", "dp3_epa_ls_high"), ("EVA", 8): ("dp3_eva_ls",), ("EVA", 4): ("dp3_eva_ls_spacing4",)}
    draw(ax, x, [fading_ber(s) for s in x], ber("dp3_epa_perfect_low", "dp3_epa_perfect_high"), MUTED, "D", "EPA, perfect CSI")
    for profile, spacing, color, marker, label in CASES:
        layout = Layout(256, 200, 18, 14, spacing)
        draw(ax, x, [fading_ber_ls(layout, profile_of(profile), s) for s in x], ber(*files[profile, spacing]), color, marker,
             label + ", LS")
    finish(fig, ax, "QPSK in Rayleigh fading, ZF equaliser", "Bit error rate", os.path.join(folder, "dp3_ber"))


if __name__ == "__main__":
    main()
