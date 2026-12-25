"""Reference data for activity 3.2 (LS estimation with linear interpolation).

Usage, from the folder python/:
    python3 -m ofdmlab.phase3.golden_3_2 --json ../tests/golden/ls_estimation.json    write inputs and expected values
    python3 -m ofdmlab.phase3.golden_3_2 --check ../tests/golden/ls_estimation.json   compare a golden file with this code
    python3 -m ofdmlab.phase3.golden_3_2 --text python.txt                            write the comparison format
    python3 -m ofdmlab.phase3.golden_3_2 --stats cpp_stats.txt                        compare C++ statistics with theory

Only the Python standard library is needed.
"""
import argparse
import json

from ..estimation import frequencies, line_weights, ls_error, ls_estimate
from ..ofdm_tx import Layout, pilots
from ..phase2.golden_2_3 import DEFAULT, pairs, same
from .chain import CASES, WIDE, header, profile_of, require, run


def self_check():
    layout = Layout(*DEFAULT)
    weights = line_weights(layout)
    for a, j, t in ((0, 0, 0.0), (4, 0, 1 / 2), (99, 12, 1 / 3), (100, 12, 5 / 9), (193, 23, 9 / 8), (199, 23, 15 / 8)):
        require(weights[a][0] == j and abs(weights[a][2] - t) < 1e-15 and abs(weights[a][1] - (1 - t)) < 1e-15,
                f"weights of position {a}")
    line = [complex(1 + 0.01 * f, 0.5 - 0.02 * f) for f in frequencies(layout)]
    row = [0j] * layout.n_fft
    for b, c in zip(layout.pilot_bins, pilots(25)):
        row[b] = c * line[layout.bins.index(b)]
    worst = max(abs(x - y) for x, y in zip(ls_estimate(layout, [row] * 14)[13], line))
    require(worst < 1e-14, "a straight line is estimated exactly")
    require(abs(ls_error(layout, [], 1.0) - 0.7059) < 1e-4, "noise factor 0.7059")


def build():
    cases, details = [], []
    for case in CASES:
        frames = []
        for layout, response, rows in run(case):
            frames.append(ls_estimate(layout, rows))
        entry = header(case)
        entry["first_symbol"] = [pairs(f[0]) for f in frames]
        entry["last_symbol"] = [pairs(f[-1]) for f in frames]
        cases.append(entry)
        details.append((layout, frames))
    return {"activity": "3.2", "note": "first_symbol[frame][position], last_symbol[frame][position]",
            "cases": cases}, details


def to_text(data, details):
    lines = []
    for c, (layout, frames) in zip(data["cases"], details):
        for f, estimate in enumerate(frames):
            for m, row in enumerate(estimate):
                lines += [f"ls {c['name']} {f} {m} {a} {v.real!r} {v.imag!r}" for a, v in enumerate(row)]
    return "\n".join(lines) + "\n"


def stats_table():
    layout, wide = Layout(*DEFAULT), Layout(*WIDE)
    rows = [("noise_a0", "Noise factor at a pilot (a = 0)", 1.0),
            ("noise_a4", "Noise factor in the middle (a = 4)", 0.5),
            ("noise_a100", "Noise factor next to DC (a = 100)", 41 / 81),
            ("noise_a199", "Noise factor at the edge (a = 199)", 274 / 64)]
    for name, shape, tag in (("EPA", layout, ""), ("EVA", layout, ""), ("EVA", wide, "_spacing4")):
        for snr in (10, 30):
            rows.append((f"mse_{name}{tag}_{snr}dB", f"MSE {name}{tag.replace('_', ', ')}, {snr} dB",
                         ls_error(shape, profile_of(name), 10.0 ** (-snr / 10))))
    return rows


def compare_stats(path):
    values = {}
    with open(path, encoding="ascii") as f:
        for line in f:
            parts = line.split()
            if len(parts) != 3 or parts[0] != "stat":
                print(f"Unexpected line in the C++ output: {line.rstrip()!r}")
                return 1
            values[parts[1]] = float(parts[2])
    table = stats_table()
    ok = set(values) == {row[0] for row in table}
    print(f"\n{'Quantity':<40}{'Theory':>13}{'C++':>13}{'Difference':>12}   Result")
    for key, title, theory in table:
        if key not in values:
            print(f"{title:<40}{theory:>13.4e}   value missing in the C++ output")
            continue
        error = values[key] / theory - 1
        good = abs(error) <= 0.05
        ok = ok and good
        print(f"{title:<40}{theory:>13.4e}{values[key]:>13.4e}{100 * error:>+11.2f}%   {'OK' if good else 'OUTSIDE +-5 %'}")
    print(f"\n{'STATISTICS AGREE WITH THEORY' if ok else 'STATISTICS DO NOT AGREE WITH THEORY'}")
    return 0 if ok else 1


def main():
    parser = argparse.ArgumentParser(description="Reference data for activity 3.2")
    parser.add_argument("--json")
    parser.add_argument("--check")
    parser.add_argument("--text")
    parser.add_argument("--stats")
    args = parser.parse_args()
    self_check()
    if args.stats:
        return compare_stats(args.stats)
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
    print("Python self-check passed: weights, straight line, noise factor")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
