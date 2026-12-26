"""Activity 3.5: selects the safety margin from the results of scripts/phase3/run_calibration.sh.

Usage: python3 -m ofdmlab.phase3.calibration RESULT_FOLDER CONFIG_FOLDER

Rule, fixed before the simulations: the smallest margin with a PER of at most 9.5 % at every SNR value.
"""
import json
import os
import sys

from .dp3_check import load

LIMIT = 0.095
MARGINS = (1, 2, 3, 4)


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    folder, configs = sys.argv[1:]
    selected = None
    print("Calibration of the safety margin: EPA, 70 Hz, LS, ZF, feedback delay 1 frame, hysteresis 1 dB\n")
    print(f"{'Margin':>7}{'SNR (dB)':>10}{'PER':>9}{'Goodput':>13}{'QPSK':>8}{'16-QAM':>8}{'64-QAM':>8}{'Changes':>10}")
    for margin in MARGINS:
        name = f"calibration_margin{margin}"
        with open(os.path.join(configs, name + ".json"), encoding="utf-8") as f:
            if json.load(f)["link_adaptation"]["margin_db"] != margin:
                raise SystemExit(f"{name}: wrong margin in the configuration")
        rows = load(folder, configs, name)
        for r in rows:
            n = r["frames"]
            print(f"{margin:>4} dB{r['snr_db']:>10.2f}{100 * r['per']:>8.2f}%{r['goodput_bps'] / 1e6:>8.3f} Mb/s"
                  f"{100 * r['frames_qpsk'] / n:>7.1f}%{100 * r['frames_16qam'] / n:>7.1f}%{100 * r['frames_64qam'] / n:>7.1f}%"
                  f"{1000 * r['modulation_changes'] / n:>10.1f}")
        worst = max(r["per"] for r in rows)
        good = worst <= LIMIT
        print(f"        largest PER {100 * worst:.2f} %: {'limit met' if good else 'above 9.5 %'}\n")
        if good and selected is None:
            selected = margin
    print("Changes: changes of the modulation for each 1000 frames")
    if selected is None:
        print("NO MARGIN MEETS THE LIMIT")
        return 1
    print(f"SELECTED MARGIN: {selected}.0 dB")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
