"""Activity 4.1: statistical comparison of the C++ program with the independent NumPy simulation (AC-9).

Usage: python python/crosscheck/compare.py CROSSCHECK_FOLDER DP3_FOLDER DP4_FOLDER [--jobs N] [--errors]

  E1  BER in AWGN, 41 points:        at most 6 points outside the 95 % interval, all |z| <= 4, chi-square <= 74.7
  E2  BER with LS estimation on EPA: all |z| <= 3.5
  E3  PER and goodput of the adaptive link on EPA, 70 Hz: all |z| <= 3.5

z is the difference divided by its standard deviation. The standard deviation comes from independent groups of
frames in the NumPy simulation. The limits were fixed before the comparison.

--errors: runs three wrong versions of the NumPy simulation instead. Each one must miss a limit.
Exit code: 0 = limits met (with --errors: every wrong version found), 1 = not, 2 = could not run.
"""
import argparse
import csv
import math
import os
import sys
from concurrent.futures import ProcessPoolExecutor

for name in ("OPENBLAS_NUM_THREADS", "OMP_NUM_THREADS", "MKL_NUM_THREADS"):
    os.environ.setdefault(name, "1")

import numpy as np  # noqa: E402

import simulate as sim  # noqa: E402

NAMES = {"qpsk": 4, "16qam": 16, "64qam": 64}
AWGN = {"qpsk": (2, 13), "16qam": (7, 20), "64qam": (12, 26)}
GATE = (25.0, 27.75, 30.5, 33.25, 36.0)
Z_AWGN, Z_FADING, CHI2, OUTSIDE = 4.0, 3.5, 74.7, 6


def rows(path, frames):
    try:
        with open(path, encoding="ascii", newline="") as f:
            table = {float(r["snr_db"]): {k: float(v) for k, v in r.items()} for r in csv.DictReader(f)}
    except OSError as error:
        print(f"ERROR: {error}", file=sys.stderr)
        raise SystemExit(2)
    if any(r["frames"] != frames for r in table.values()):
        print(f"ERROR: {path}: {frames} frames expected for each point", file=sys.stderr)
        raise SystemExit(2)
    return table


def ber_task(task):
    """Mean and variance (for one frame) of the bit error rate."""
    seed, order, snr, frames, fading, factor = task
    rate = sim.fixed_link(seed, order, snr, frames, fading, factor) / (sim.PAYLOAD * sim.PACKETS[order])
    return rate.mean(), rate.var(ddof=1), frames


def adaptive_task(task):
    """PER and goodput, each with its standard deviation, from independent links."""
    seed, snr, frames, options = task
    packets, lost = sim.adaptive_link(seed, snr, frames, **options)
    links = len(packets)
    per = lost.sum() / packets.sum()
    per_sd = np.std(lost - per * packets, ddof=1) * math.sqrt(links) / packets.sum()
    to_rate = sim.PAYLOAD / (frames / links * sim.FRAME_S)
    good = (packets - lost) * to_rate
    return per, per_sd, good.mean(), good.std(ddof=1) / math.sqrt(links), frames


def table(title, header, lines):
    width = [max(len(r[i]) for r in [header] + lines) for i in range(len(header))]
    print(f"\n{title}")
    for r in [header] + lines:
        print("  " + "  ".join(c.rjust(w) for c, w in zip(r, width)))


def compare_ber(pool, title, points, factor=1.0):
    """points: (name, order, SNR, C++ row, NumPy frames, fading, seed). Returns the list of z."""
    results = pool.map(ber_task, [(seed, order, snr, frames, fading, factor)
                                  for _, order, snr, _, frames, fading, seed in points])
    zs, lines = [], []
    for (name, _, snr, row, _, _, _), (mean, variance, frames) in zip(points, results):
        z = (row["ber"] - mean) / math.sqrt(variance / row["frames"] + variance / frames)
        zs.append(z)
        lines.append([name, f"{snr:g}", f"{row['ber']:.4e}", f"{mean:.4e}", f"{100 * (row['ber'] / mean - 1):+.2f} %", f"{z:+.2f}"])
    table(title, ["Modulation", "SNR (dB)", "BER C++", "BER NumPy", "Difference", "z"], lines)
    return zs


def awgn_points(folder, parts):
    points, seed = [], 41000
    for name, (first, last) in AWGN.items():
        for part, cpp_frames, frames in parts:
            data = rows(os.path.join(folder, f"crosscheck_{name}_{part}.csv"), cpp_frames)
            wanted = range(first, last - 2) if part == "low" else range(last - 2, last + 1)
            if sorted(data) != [float(s) for s in wanted]:
                print(f"ERROR: crosscheck_{name}_{part}.csv: wrong SNR values", file=sys.stderr)
                raise SystemExit(2)
            for snr in sorted(data):
                seed += 1
                points.append((name, NAMES[name], snr, data[snr], frames, False, seed))
    return points


def compare_adaptive(pool, folder, snrs, frames, seed, **options):
    cpp = [rows(os.path.join(folder, f"gate_adaptive_s{s}.csv"), 10000) for s in range(1, 9)]
    results = pool.map(adaptive_task, [(seed + i, snr, frames, options) for i, snr in enumerate(snrs)])
    zs, lines = [], []
    for snr, (per, per_sd, good, good_sd, n) in zip(snrs, results):
        cpp_per, cpp_good = (float(np.mean([t[snr][k] for t in cpp])) for k in ("per", "goodput_bps"))
        wider = math.sqrt(1 + n / 80000)                    # C++: 8 x 10,000 frames, same variance for one frame
        z = [(cpp_per - per) / (per_sd * wider), (cpp_good - good) / (good_sd * wider)]
        zs += z
        lines.append([f"{snr:g}", f"{100 * cpp_per:.2f} %", f"{100 * per:.2f} %", f"{z[0]:+.2f}",
                      f"{cpp_good / 1e6:.2f}", f"{good / 1e6:.2f}", f"{z[1]:+.2f}"])
    table("E3: adaptive link, EPA, 70 Hz, LS estimation, delay of 1 frame",
          ["SNR (dB)", "PER C++", "PER NumPy", "z", "Goodput C++ (Mb/s)", "NumPy (Mb/s)", "z "], lines)
    return zs


def judge_awgn(zs):
    outside, largest, chi2 = sum(abs(z) > 1.96 for z in zs), max(map(abs, zs)), sum(z * z for z in zs)
    print(f"  {len(zs)} points: {outside} outside the 95 % interval, largest |z| {largest:.2f}, chi-square {chi2:.1f}")
    return outside, largest, chi2


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("folders", nargs=3)
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--errors", action="store_true")
    args = parser.parse_args()
    own, dp3, dp4 = args.folders
    if "ofdmlab" in sys.modules:
        print("ERROR: the independent simulation must not use ofdmlab", file=sys.stderr)
        return 2
    items = []
    with ProcessPoolExecutor(args.jobs) as pool:
        if args.errors:
            print("Three wrong versions of the NumPy simulation. Each one must miss a limit.")
            print("\nError 1: noise variance 5 % too large")
            zs = compare_ber(pool, "AWGN", awgn_points(own, [("low", 1000, 1000)]), 1.05)
            outside, largest, _ = judge_awgn(zs)
            items.append(("noise variance 5 % too large", outside > OUTSIDE or largest > Z_AWGN, f"largest |z| {largest:.1f}"))
            for number, name, options in ((2, "no safety margin", {"margin_db": 0.0}), (3, "feedback delay of 2 frames", {"delay": 2})):
                print(f"\nError {number}: {name}")
                largest = max(map(abs, compare_adaptive(pool, dp4, (25.0, 30.5), 40000, 44000 + 10 * number, **options)))
                items.append((name, largest > Z_FADING, f"largest |z| {largest:.1f}"))
            good, final = ("FOUND", "MISSED"), ("ALL ERRORS FOUND", "AN ERROR WAS NOT FOUND")
        else:
            print("Independent NumPy simulation against C++")
            outside, largest, chi2 = judge_awgn(compare_ber(
                pool, "E1: AWGN", awgn_points(own, [("low", 1000, 4000), ("high", 20000, 40000)])))
            items += [("E1: points outside the 95 % interval, at most 6 of 41", outside <= OUTSIDE, str(outside)),
                      ("E1: largest |z| at most 4", largest <= Z_AWGN, f"{largest:.2f}"),
                      ("E1: chi-square at most 74.7", chi2 <= CHI2, f"{chi2:.1f}")]
            low, high = rows(os.path.join(dp3, "dp3_epa_ls_low.csv"), 40000), rows(os.path.join(dp3, "dp3_epa_ls_high.csv"), 200000)
            zs = compare_ber(pool, "E2: EPA, LS estimation, ZF", [
                ("qpsk", 4, snr, data[snr], 40000, True, 42000 + int(snr)) for snr, data in ((10.0, low), (20.0, low), (30.0, high))])
            items.append(("E2: largest |z| at most 3.5", max(map(abs, zs)) <= Z_FADING, f"{max(map(abs, zs)):.2f}"))
            zs = compare_adaptive(pool, dp4, GATE, 80000, 43000)
            items.append(("E3: largest |z| at most 3.5", max(map(abs, zs)) <= Z_FADING, f"{max(map(abs, zs)):.2f}"))
            good, final = ("PASS", "FAIL"), ("CROSS-CHECK: AGREEMENT", "CROSS-CHECK: LIMIT MISSED")
    print("\nSummary")
    for name, ok, text in items:
        print(f"  {good[0] if ok else good[1]:<7}{name:<56}{text}")
    ok = all(i[1] for i in items)
    print("\n" + (final[0] if ok else final[1]))
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
