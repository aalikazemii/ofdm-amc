"""Reference data for activity 3.3 (noise variance, equalisers, simulations with fading).

Usage, from the folder python/:
    python3 -m ofdmlab.phase3.golden_3_3 --json ../tests/golden/equalizers.json    write inputs and expected values
    python3 -m ofdmlab.phase3.golden_3_3 --check ../tests/golden/equalizers.json   compare a golden file with this code
    python3 -m ofdmlab.phase3.golden_3_3 --text python.txt                         write the comparison format
    python3 -m ofdmlab.phase3.golden_3_3 --stats cpp_stats.txt                     compare the noise estimate with theory
    python3 -m ofdmlab.phase3.golden_3_3 --theory RESULT.csv CONFIG.json ...       compare the QPSK BER in fading with theory

Only the Python standard library is needed.
"""
import argparse
import csv
import json
import math
import random

from ..equalizer import KINDS, equalize, null_bin_variance
from ..estimation import data_values, fading_ber, fading_ber_ls, ls_estimate
from ..ofdm_rx import extract_data
from ..ofdm_tx import Layout
from ..phase2.golden_2_3 import pairs, same
from .chain import CASES, header, profile_of, require, run

FLOOR = 1e-12


def self_check():
    y, h = 0.1 + 0.3j, 0.3 + 0.4j
    for kind, expected in zip(KINDS, (0.6 + 0.2j, 0.5 + 0.5j / 3, 0.6 + 0.2j)):
        x, snr = equalize(kind, y, h, 0.05)
        require(abs(x - expected) < 1e-15 and abs(snr - 5) < 1e-14, f"example by hand, {kind}")
    require(abs(fading_ber(10) - 4.356e-2) < 1e-5, "R-2 at 10 dB")


def single_values():
    """(kind of case, Y, H, variance) for one subcarrier. The inputs are short decimal numbers."""
    gen = random.Random(33)
    part = lambda limit: round(gen.uniform(-limit, limit), 3)
    out = [("single", 0.1 + 0.3j, 0.3 + 0.4j, 0.05)]
    for _ in range(20):
        out.append(("single", complex(part(2), part(2)), complex(part(1.5), part(1.5)), round(gen.uniform(0.001, 1), 4)))
    y = 0.7 - 0.2j
    for h in (1e-8 + 0j, 1e-8j, 1e-6 + 1e-6j, 0j):
        out += [("special", y, h, 0.1), ("special", y, h, 1e-13), ("special", y, h, 0.0)]
    out.append(("special", y, 0.6 - 0.8j, 0.0))
    return out


def build():
    singles = []
    for case, y, h, variance in single_values():
        entry = {"case": case, "y": pairs([y])[0], "h": pairs([h])[0], "variance": variance}
        for kind in KINDS:
            x, snr = equalize(kind, y, h, variance, FLOOR)
            require(all(map(math.isfinite, (x.real, x.imag, snr))), "finite results")
            entry[kind] = pairs([x])[0]
        entry["snr"] = snr
        singles.append(entry)
    cases, details = [], []
    for case in CASES:
        entry, frames = header(case), []
        entry["variance"] = []
        for layout, _, rows in run(case):
            variance = null_bin_variance(layout, rows)
            entry["variance"].append(variance)
            data, estimate = extract_data(layout, rows), data_values(layout, ls_estimate(layout, rows))
            frames.append([[equalize(kind, y, h, variance, FLOOR) for y, h in zip(data, estimate)] for kind in KINDS])
        cases.append(entry)
        details.append(frames)
    return {"activity": "3.3", "floor": FLOOR, "single_values": singles, "cases": cases}, details


def to_text(data, details):
    lines = []
    for i, s in enumerate(data["single_values"]):
        for kind in KINDS:
            lines.append(f"{s['case']} {i} {kind} {s[kind][0]!r} {s[kind][1]!r}")
        lines.append(f"{s['case']}snr {i} {s['snr']!r}")
    for c, frames in zip(data["cases"], details):
        for f, (variance, results) in enumerate(zip(c["variance"], frames)):
            lines.append(f"variance {c['name']} {f} {variance!r}")
            if f:                                    # all data values of the first frame only
                continue
            for kind, values in zip(KINDS, results):
                lines += [f"{kind} {c['name']} {i} {x.real!r} {x.imag!r}" for i, (x, _) in enumerate(values)]
            lines += [f"snr {c['name']} {i} {g!r}" for i, (_, g) in enumerate(results[0])]
    return "\n".join(lines) + "\n"


def compare_stats(path):
    with open(path, encoding="ascii") as f:
        values = {p[1]: float(p[2]) for p in (line.split() for line in f)}
    count = 56 * 14
    table = (("noise_mean", "Noise estimate / true variance", 1.0, 0.99, 1.01),
             ("noise_std", "Relative standard deviation", 1 / math.sqrt(count), 0.032, 0.040))
    ok = set(values) == {row[0] for row in table}
    print(f"\n{'Quantity':<40}{'Theory':>10}{'C++':>10}{'Allowed range':>20}   Result")
    for key, title, theory, low, high in table:
        good = low <= values.get(key, math.nan) <= high
        ok = ok and good
        print(f"{title:<40}{theory:>10.4f}{values.get(key, math.nan):>10.4f}{f'{low} .. {high}':>20}   {'OK' if good else 'OUTSIDE'}")
    return 0 if ok else 1


def compare_theory(args):
    print(f"\n{'QPSK in fading':<34}{'SNR':>6}{'Frames':>8}{'BER theory':>13}{'BER C++':>13}{'Difference':>12}   Result")
    ok = len(args) % 2 == 0
    for result, path in zip(args[::2], args[1::2]):
        with open(path, encoding="utf-8") as f:
            config = json.load(f)
        o = config["ofdm"]
        layout = Layout(o["n_fft"], o["n_active_subcarriers"], o["n_cp"], o["n_symbols_per_frame"], o["pilot_spacing"])
        with open(result, encoding="ascii", newline="") as f:
            for row in csv.DictReader(f):
                snr = float(row["snr_db"])
                if config["receiver"]["estimator"] == "perfect":
                    theory = fading_ber(snr)
                else:
                    theory = fading_ber_ls(layout, profile_of(config["channel"]["pdp"]), snr)
                error = float(row["ber"]) / theory - 1
                good = abs(error) <= 0.10
                ok = ok and good
                print(f"{config['profile']:<34}{snr:>6.1f}{row['frames']:>8}{theory:>13.4e}{float(row['ber']):>13.4e}"
                      f"{100 * error:>+11.2f}%   {'OK' if good else 'OUTSIDE +-10 %'}")
    return 0 if ok else 1


def main():
    parser = argparse.ArgumentParser(description="Reference data for activity 3.3")
    parser.add_argument("--json")
    parser.add_argument("--check")
    parser.add_argument("--text")
    parser.add_argument("--stats")
    parser.add_argument("--theory", nargs="+", help="pairs of result file and configuration file")
    args = parser.parse_args()
    self_check()
    if args.stats:
        return compare_stats(args.stats)
    if args.theory:
        return compare_theory(args.theory)
    data, details = build()
    if args.json:
        with open(args.json, "w", encoding="ascii", newline="\n") as f:
            f.write(json.dumps(data).replace("], [", "],\n[").replace("}, {", "},\n{") + "\n")
    if args.check:
        with open(args.check, encoding="ascii") as f:
            require(same(json.load(f), data), f"{args.check} agrees with the Python code")
    if args.text:
        with open(args.text, "w", encoding="ascii", newline="\n") as f:
            f.write(to_text(data, details))
    print("Python self-check passed: example by hand, theory, finite results")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
