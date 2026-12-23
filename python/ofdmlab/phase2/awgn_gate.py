"""Activity 2.8: compare the AWGN sweeps of ofdm_sim with theory (AC-4, gate item G3).

Usage, from the main folder:
    PYTHONPATH=python python3 -m ofdmlab.phase2.awgn_gate results/dp2 configs/awgn_qpsk.json ...

Only the Python standard library is needed. Exit code: 0 = passed, 1 = failed.
"""
import argparse
import csv
import json
import math
import os

from ..awgn import equivalent_snr, theory_ber, theory_ber_by_levels
from ..simulation import COLUMNS

LIMIT_DB = 0.2
NAMES = {4: "QPSK", 16: "16-QAM", 64: "64-QAM"}


def theory_per(order, snr_db, packet_bits):
    """A packet is wrong if at least one of its bits is wrong."""
    return -math.expm1(packet_bits * math.log1p(-theory_ber(order, snr_db)))


def load(folder, config_path):
    """Configuration, result rows (numbers) and run information of one sweep."""
    with open(config_path, encoding="utf-8") as f:
        config = json.load(f)
    base = os.path.join(folder, config["profile"])
    with open(base + ".csv", encoding="ascii", newline="") as f:
        reader = csv.DictReader(f)
        if tuple(reader.fieldnames or ()) != COLUMNS:
            raise SystemExit(f"{base}.csv: wrong header line")
        rows = [{k: float(v) for k, v in row.items()} for row in reader]
    with open(base + "_run.json", encoding="utf-8") as f:
        info = json.load(f)
    return config, rows, info


def contains(actual, wanted):
    """Every entry of the configuration file was really used by the program."""
    if isinstance(wanted, dict):
        return isinstance(actual, dict) and all(k in actual and contains(actual[k], v) for k, v in wanted.items())
    return actual == wanted


def check_sweep(config, rows, info):
    order = config["link_adaptation"]["fixed_modulation"]
    packet_bits = config["packet"]["payload_bits_per_packet"] + 16
    sweep = config["sweep"]
    problems = []
    start, stop, step = sweep["snr_db"]
    wanted = [start + i * step for i in range(math.floor((stop - start) / step + 1e-9) + 1)]
    if [r["snr_db"] for r in rows] != wanted:
        return [f"SNR points are {[r['snr_db'] for r in rows]} instead of {wanted}"], 0.0
    if config["channel"]["type"] != "awgn" or not contains(info["config"], config):
        problems.append("the run information does not contain this configuration")
    for snr in wanted:
        if abs(theory_ber(order, snr) / theory_ber_by_levels(order, snr) - 1) > 1e-6:
            problems.append(f"the two formulas for the theory differ at {snr} dB")
    if theory_ber(order, wanted[0]) < 1e-1 or theory_ber(order, wanted[-1]) > 1e-5:
        problems.append("the sweep does not cover BER 1e-1 to 1e-5")

    print(f"\n{NAMES[order]}\n{'SNR (dB)':>8}{'Frames':>8}{'Bit errors':>12}{'BER theory':>12}{'BER C++':>11}"
          f"{'Shift (dB)':>12}{'PER theory':>12}{'PER C++':>10}   Result")
    worst = 0.0
    for r in rows:
        snr = r["snr_db"]
        ber = r["bit_errors"] / r["bits"]
        per = r["packet_errors"] / r["packets"]
        shift = snr - equivalent_snr(order, ber) if ber > 0 else math.inf
        worst = max(worst, abs(shift))
        # Second check. Close to PER = 1 the +-0.2 dB range is narrower than the random variation of
        # the few correct packets, so four standard deviations of the measurement are added.
        expected = theory_per(order, snr, packet_bits)
        spread = 4 * math.sqrt(expected * (1 - expected) / r["packets"])
        per_ok = theory_per(order, snr + LIMIT_DB, packet_bits) - spread <= per \
            <= theory_per(order, snr - LIMIT_DB, packet_bits) + spread
        enough = r["packet_errors"] >= sweep["min_packet_errors"]
        good = abs(shift) <= LIMIT_DB and per_ok and enough
        note = "OK" if good else "OUTSIDE" if enough else "TOO FEW ERRORS"
        if not good:
            problems.append(f"{snr} dB: {note}")
        print(f"{snr:>8.1f}{r['frames']:>8.0f}{r['bit_errors']:>12.0f}{theory_ber(order, snr):>12.3e}{ber:>11.3e}"
              f"{shift:>+12.3f}{expected:>12.3e}{per:>10.3e}   {note}")
    return problems, worst


def main():
    parser = argparse.ArgumentParser(description="AWGN gate: simulation against theory")
    parser.add_argument("folder", help="folder with the result files of ofdm_sim")
    parser.add_argument("configs", nargs="+")
    args = parser.parse_args()
    all_problems, summary, orders = [], [], set()
    for path in args.configs:
        config, rows, info = load(args.folder, path)
        problems, worst = check_sweep(config, rows, info)
        all_problems += [f"{config['profile']}: {p}" for p in problems]
        order = config["link_adaptation"]["fixed_modulation"]
        orders.add(order)
        summary.append((NAMES[order], len(rows), info["frames"], worst, info["duration_s"],
                        info["frames_per_second"], info["program_version"], not problems))
    print(f"\n{'Summary':<10}{'Points':>7}{'Frames':>9}{'Largest shift':>16}{'Time (s)':>10}{'Frames/s':>10}   {'Version':<24}Result")
    for name, points, frames, worst, seconds, rate, version, good in summary:
        print(f"{name:<10}{points:>7}{frames:>9}{worst:>13.3f} dB{seconds:>10.1f}{rate:>10.0f}   {version:<24}"
              f"{'OK' if good else 'FAILED'}")
    if orders != set(NAMES):
        all_problems.append("not all three modulations were tested")
    for p in all_problems:
        print("PROBLEM:", p)
    print(f"\n{'AWGN GATE FAILED' if all_problems else 'AWGN GATE PASSED'} (limit +-{LIMIT_DB} dB at every point)")
    return 1 if all_problems else 0


if __name__ == "__main__":
    raise SystemExit(main())
