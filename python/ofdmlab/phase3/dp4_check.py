"""Decision point DP4: evaluates the results of scripts/phase3/run_dp4.sh.

Usage: python3 -m ofdmlab.phase3.dp4_check DEFAULT_CONFIG RESULT_FOLDER

Limits (AC-8, fixed before the simulations; EPA, LS, ZF, margin 3 dB):
  PER of the adaptive link at most 10 %, upper limit of the 95 % interval at most 12 %, 70 Hz, 25 to 36 dB
  goodput at least 95 % of the best fixed modulation, same points
  hysteresis of 1 dB removes at least 30 % of the modulation changes, 10 Hz, 20, 25 and 30 dB
  genie (delay 0): goodput not below the adaptive link with a delay of 1 frame, 70 Hz, 25 to 36 dB
Everything else is reported without a limit. Also writes the tables of the report as Markdown (dp4_tables.md).
Only the Python standard library is needed.
"""
import csv
import json
import math
import os
import sys

from .dp3_check import Report
from .dp4_runs import FIXED, SEEDS, config_of, runs

T_975 = 2.3646                  # Student t, 7 degrees of freedom
NAMES = {"qpsk": "QPSK", "16qam": "16-QAM", "64qam": "64-QAM"}


def load(default, folder, name):
    """{SNR: row}. The result must belong to the configuration that dp4_runs.py describes."""
    want = config_of(default, name, folder)
    with open(os.path.join(folder, name + "_run.json"), encoding="utf-8") as f:
        used = json.load(f)["config"]
    for section, values in want.items():
        same = all(used[section].get(k) == v for k, v in values.items()) if isinstance(values, dict) else used.get(section) == values
        if not same and section != "output":
            raise SystemExit(f"{name}: the result file was made with another configuration ({section}). Run run_dp4.sh again.")
    with open(os.path.join(folder, name + ".csv"), encoding="ascii", newline="") as f:
        rows = {float(r["snr_db"]): {k: float(v) for k, v in r.items()} for r in csv.DictReader(f)}
    start, stop, step = want["sweep"]["snr_db"]
    if len(rows) != round((stop - start) / step) + 1 or any(r["frames"] != want["sweep"]["max_frames"] for r in rows.values()):
        raise SystemExit(f"{name}: the result file is not complete")
    return rows


def interval(values):
    """Mean and half width of the 95 % interval from independent simulations."""
    mean = math.fsum(values) / len(values)
    s = math.sqrt(math.fsum((v - mean) ** 2 for v in values) / (len(values) - 1))
    return mean, T_975 * s / math.sqrt(len(values))


class Tables:
    """Prints a table and keeps it as Markdown."""

    def __init__(self):
        self.markdown = []

    def show(self, title, header, rows):
        width = [max(len(str(r[i])) for r in [header] + rows) for i in range(len(header))]
        print(f"\n{title}")
        for r in [header] + rows:
            print("  " + "  ".join(str(c).rjust(w) for c, w in zip(r, width)))
        self.markdown += [f"### {title}", "", "| " + " | ".join(header) + " |", "|" + "---|" * len(header)]
        self.markdown += ["| " + " | ".join(str(c) for c in r) + " |" for r in rows] + [""]


def percent(x, digits=2):
    return f"{100 * x:.{digits}f} %"


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    with open(sys.argv[1], encoding="utf-8") as f:
        default = json.load(f)
    folder = sys.argv[2]
    data = {name: load(default, folder, name) for name in runs()}
    report, tables = Report("DP4 SIMULATIONS"), Tables()
    db = lambda s: f"{s:g}"
    mbps = lambda r: f"{r['goodput_bps'] / 1e6:.2f}"
    print("DP4: adaptive against fixed modulation")

    # gate points
    def seeds(kind, snr, key):
        return interval([data[f"gate_{kind}_s{s}"][snr][key] for s in SEEDS])
    snrs = sorted(data["gate_adaptive_s1"])
    rows, worst_per, worst_upper, worst_ratio, worst_genie = [], 0.0, 0.0, math.inf, math.inf
    for snr in snrs:
        per, half = seeds("adaptive", snr, "per")
        rate, rate_half = seeds("adaptive", snr, "goodput_bps")
        fixed = {n: seeds(n, snr, "goodput_bps")[0] for n in FIXED}
        best = max(fixed, key=fixed.get)
        genie = seeds("genie", snr, "goodput_bps")[0]
        worst_per, worst_upper = max(worst_per, per), max(worst_upper, per + half)
        worst_ratio, worst_genie = min(worst_ratio, rate / fixed[best]), min(worst_genie, genie / rate)
        rows.append([db(snr), percent(per), f"{100 * (per - half):.2f} to {100 * (per + half):.2f} %", f"{rate / 1e6:.2f}",
                     f"{fixed[best] / 1e6:.2f} ({NAMES[best]})", percent(rate / fixed[best], 1), f"{genie / 1e6:.2f}"])
    tables.show("Gate points: EPA, 70 Hz, 8 simulations of 10,000 frames each",
                ["SNR (dB)", "PER adaptive", "95 % interval", "Goodput adaptive (Mb/s)", "Best fixed (Mb/s)", "Ratio", "Genie (Mb/s)"], rows)
    report.add("AC-8: PER at most 10 %, 25 to 36 dB", worst_per <= 0.10, f"largest {percent(worst_per)}")
    report.add("AC-8: upper limit of the PER interval at most 12 %", worst_upper <= 0.12, f"largest {percent(worst_upper)}")
    report.add("AC-8: goodput at least 95 % of the best fixed modulation", worst_ratio >= 0.95, f"smallest {percent(worst_ratio, 1)}")

    # hysteresis
    rows, cuts = [], {10: [], 70: []}
    for doppler in (10, 70):
        off, on = data[f"hysteresis0_{doppler}hz"], data[f"hysteresis1_{doppler}hz"]
        for snr in sorted(off):
            a, b = off[snr], on[snr]
            cut = 1 - b["modulation_changes"] / a["modulation_changes"]
            cuts[doppler].append(cut)
            rows.append([doppler, db(snr), f"{1000 * a['modulation_changes'] / a['frames']:.1f}",
                         f"{1000 * b['modulation_changes'] / b['frames']:.1f}", percent(cut, 1)] + ([mbps(a), mbps(b)] if doppler == 70 else ["-", "-"]))
    tables.show("Hysteresis: changes of the modulation for each 1000 frames, EPA",
                ["Doppler (Hz)", "SNR (dB)", "Without", "With 1 dB", "Fewer changes", "Goodput without (Mb/s)", "Goodput with (Mb/s)"], rows)
    print("  The goodput at 10 Hz is not shown: the channel changes so slowly that 40,000 frames give no exact average")
    report.add("AC-8: hysteresis, at least 30 % fewer changes, 10 Hz", min(cuts[10]) >= 0.30, f"smallest {percent(min(cuts[10]), 1)}")
    report.add("Genie: goodput not below a delay of 1 frame", worst_genie >= 1.0, f"smallest ratio {percent(worst_genie, 1)}")

    # curves
    def comparison(title, prefix, adaptive):
        out, ratio = [], math.inf
        for snr, a in sorted(data[adaptive].items()):
            fixed = {n: data[f"{prefix}_{n}"][snr] for n in FIXED}
            best = max(r["goodput_bps"] for r in fixed.values())
            ratio = min(ratio, a["goodput_bps"] / best) if snr >= 15 else ratio
            out.append([db(snr), percent(a["per"], 1)] + [percent(r["per"], 1) for r in fixed.values()]
                       + [mbps(a)] + [mbps(r) for r in fixed.values()]
                       + [" / ".join(f"{100 * a[k] / a['frames']:.0f}" for k in ("frames_qpsk", "frames_16qam", "frames_64qam"))])
        tables.show(title, ["SNR (dB)", "PER adaptive", "QPSK", "16-QAM", "64-QAM", "Goodput adaptive (Mb/s)", "QPSK ", "16-QAM ",
                            "64-QAM ", "Share QPSK / 16 / 64 (%)"], out)
        met = [s for s in sorted(data[adaptive]) if all(data[adaptive][t]["per"] <= 0.10 for t in data[adaptive] if t >= s)]
        print(f"  PER at most 10 %: {f'from {met[0]:g} dB' if met else 'at no tested SNR value'};"
              f" smallest goodput ratio from 15 dB: {percent(ratio, 1)}")
    comparison("EPA, 70 Hz, pilot spacing 8", "curve", "curve_adaptive")
    comparison("EVA, 70 Hz, pilot spacing 8", "eva8", "eva8_adaptive")
    comparison("EVA, 70 Hz, pilot spacing 4", "eva4", "eva4_adaptive")

    # feedback delay and channel knowledge
    kinds = (("curve_genie", "Delay 0 (genie)"), ("curve_adaptive", "Delay 1"), ("curve_delay2", "Delay 2"), ("curve_perfect", "Delay 1, perfect CSI"))
    rows = [[db(snr)] + [f"{percent(data[k][snr]['per'], 1)}, {mbps(data[k][snr])}" for k, _ in kinds] for snr in sorted(data["curve_genie"])]
    tables.show("Feedback delay and channel knowledge: PER and goodput (Mb/s), EPA, 70 Hz", ["SNR (dB)"] + [t for _, t in kinds], rows)

    # quality measure and outage
    rows, equal, outage = [], True, []
    for name, title in (("study_epa", "EPA"), ("study_eva4", "EVA, spacing 4")):
        with open(os.path.join(folder, name + "_quality.csv"), encoding="ascii", newline="") as f:
            study = {(r["quality"], float(r["snr_db"])): {k: float(v) for k, v in r.items() if k != "quality"} for r in csv.DictReader(f)}
        if set(study) != {(q, s) for q in ("effective", "mean") for s in data[name]}:
            raise SystemExit(f"{name}_quality.csv: wrong set of rows")
        for snr, r in sorted(data[name].items()):
            a, b = study["effective", snr], study["mean", snr]
            equal = equal and all(a[k] == r[k] for k in ("frames", "packet_errors", "modulation_changes"))
            rows.append([title, db(snr), percent(a["per"], 1), percent(b["per"], 1), mbps(a), mbps(b), percent(a["outage"], 1)])
            outage.append(a["outage"])
    tables.show("Quality measure: effective SNR against the plain average SNR, and outage", ["Channel", "SNR (dB)", "PER effective",
                "PER average", "Goodput effective (Mb/s)", "Goodput average (Mb/s)", "Outage"], rows)
    print("  Outage: share of the frames in which even QPSK misses the SNR for a PER of 10 % (11.40 dB, without margin)")
    report.add("Program for the quality measure agrees with ofdm_sim", equal, "exact" if equal else "different")
    report.add("Behaviour below 25 dB, EVA and 70 Hz hysteresis reported", all(0 <= o <= 1 for o in outage), "see tables")

    with open(os.path.join(folder, "dp4_tables.md"), "w", encoding="ascii", newline="\n") as f:
        f.write("\n".join(tables.markdown))
    return report.finish()


if __name__ == "__main__":
    raise SystemExit(main())
