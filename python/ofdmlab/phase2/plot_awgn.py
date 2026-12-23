"""Figure of the AWGN sweeps: lines = theory, markers = ofdm_sim. Needs matplotlib (python/requirements.txt).

Usage, from the main folder:
    PYTHONPATH=python .venv/bin/python -m ofdmlab.phase2.plot_awgn results/dp2 results/dp2/awgn_ber_per configs/awgn_qpsk.json ...
"""
import argparse

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402

from ..awgn import theory_ber  # noqa: E402
from .awgn_gate import NAMES, load, theory_per  # noqa: E402

STYLE = {4: ("#257de0", "o"), 16: ("#f47230", "s"), 64: ("#00b894", "^")}
INK, MUTED, GRID = "#191919", "#666666", "#e4e4e4"


def main():
    parser = argparse.ArgumentParser(description="Figure of the AWGN sweeps")
    parser.add_argument("folder")
    parser.add_argument("output", help="file name without extension; .png and .pdf are written")
    parser.add_argument("configs", nargs="+")
    args = parser.parse_args()
    plt.rcParams.update({"font.size": 10, "text.color": INK, "axes.labelcolor": INK, "xtick.color": MUTED,
                         "ytick.color": MUTED, "axes.edgecolor": MUTED, "pdf.fonttype": 42})
    fig, axes = plt.subplots(1, 2, figsize=(10, 4.8), sharex=True)
    for path in args.configs:
        config, rows, _ = load(args.folder, path)
        order = config["link_adaptation"]["fixed_modulation"]
        bits = config["packet"]["payload_bits_per_packet"] + 16
        color, marker = STYLE[order]
        snr = [r["snr_db"] for r in rows]
        fine = [snr[0] + (snr[-1] - snr[0]) * i / 300 for i in range(301)]
        for ax, curve, column in ((axes[0], [theory_ber(order, s) for s in fine], "ber"),
                                  (axes[1], [theory_per(order, s, bits) for s in fine], "per")):
            ax.plot(fine, curve, color=color, linewidth=2, zorder=2)
            ax.plot(snr, [r[column] for r in rows], marker, color=color, markersize=7, markeredgecolor="white",
                    markeredgewidth=1.2, zorder=3)
        axes[0].annotate(NAMES[order], (fine[-1], theory_ber(order, fine[-1])), xytext=(0, -7),
                         textcoords="offset points", ha="center", va="top", fontsize=9)
        axes[1].annotate(NAMES[order], (fine[-1], theory_per(order, fine[-1], bits)), xytext=(0, -7),
                         textcoords="offset points", ha="center", va="top", fontsize=9)
    for ax, title, low, high in ((axes[0], "Bit error rate (BER)", 1e-6, 0.3),
                                 (axes[1], "Packet error rate (PER), 1040 bits", 1e-3, 1.6)):
        ax.set_yscale("log")
        ax.set_ylim(low, high)
        ax.set_xlim(1, 28)
        ax.set_xlabel("$E_s/N_0$ per data subcarrier (dB)")
        ax.set_title(title, fontsize=11, loc="left")
        ax.grid(True, which="major", color=GRID, linewidth=0.8, zorder=0)
        ax.set_axisbelow(True)
        for side in ("top", "right"):
            ax.spines[side].set_visible(False)
    handles = [plt.Line2D([], [], color=STYLE[m][0], marker=STYLE[m][1], linewidth=2, markersize=7,
                          markeredgecolor="white", label=NAMES[m]) for m in STYLE]
    handles += [plt.Line2D([], [], color=MUTED, linewidth=2, label="line: theory"),
                plt.Line2D([], [], color=MUTED, marker="o", linestyle="", markersize=7, label="marker: C++ simulation")]
    fig.legend(handles=handles, loc="lower center", ncol=5, frameon=False, fontsize=9)
    fig.suptitle("OFDM link in AWGN: simulation and theory", x=0.02, ha="left", fontsize=13, fontweight="bold")
    fig.tight_layout(rect=(0, 0.06, 1, 0.98))
    for extension in (".png", ".pdf"):
        fig.savefig(args.output + extension, dpi=200)
        print("written:", args.output + extension)


if __name__ == "__main__":
    main()
