"""Reference data for activity 3.1 (perfect CSI).

Usage, from the folder python/:
    python3 -m ofdmlab.phase3.golden_3_1 --json ../tests/golden/perfect_csi.json    write inputs and expected values
    python3 -m ofdmlab.phase3.golden_3_1 --check ../tests/golden/perfect_csi.json   compare a golden file with this code
    python3 -m ofdmlab.phase3.golden_3_1 --text python.txt                          write the comparison format

Only the Python standard library is needed.
"""
import argparse
import json

from ..estimation import frequencies, perfect_estimate
from ..ofdm_tx import Layout
from ..phase2.golden_2_3 import DEFAULT, pairs, same
from .chain import CASES, header, require, run


def self_check():
    layout = Layout(*DEFAULT)
    require([layout.bins[a] for a in (0, 99, 100, 199)] == [156, 255, 1, 100], "bins of positions 0, 99, 100, 199")
    require([frequencies(layout)[a] for a in (0, 99, 100, 199)] == [-100, -1, 1, 100], "frequency index")
    estimate = perfect_estimate(layout, list(range(256)))
    require(len(estimate) == 14 and all(row == layout.bins for row in estimate), "value of the bin, every symbol")


def build():
    cases = []
    for case in CASES:
        frames = [perfect_estimate(layout, response)[0] for layout, response, _ in run(case, with_signal=False)]
        cases.append({**header(case), "estimate": [pairs(f) for f in frames]})
    return {"activity": "3.1", "note": "estimate[frame][position]; the same in every OFDM symbol", "cases": cases}


def to_text(data):
    lines = []
    for c in data["cases"]:
        for f, values in enumerate(c["estimate"]):
            for m in (0, 7, c["n_symbols"] - 1):
                lines += [f"perfect {c['name']} {f} {m} {a} {re!r} {im!r}" for a, (re, im) in enumerate(values)]
    return "\n".join(lines) + "\n"


def main():
    parser = argparse.ArgumentParser(description="Reference data for activity 3.1")
    parser.add_argument("--json")
    parser.add_argument("--check")
    parser.add_argument("--text")
    args = parser.parse_args()
    self_check()
    data = build()
    if args.json:
        with open(args.json, "w", encoding="ascii", newline="\n") as f:
            f.write(json.dumps(data).replace("], [", "],\n[").replace("}, {", "},\n{") + "\n")
    if args.check:
        with open(args.check, encoding="ascii") as f:
            require(same(json.load(f), data), f"{args.check} agrees with the Python code")
    if args.text:
        with open(args.text, "w", encoding="ascii", newline="\n") as f:
            f.write(to_text(data))
    print("Python self-check passed: order of the bins, frequency index, all symbols equal")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
