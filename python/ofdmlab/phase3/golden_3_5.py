"""Reference data for activity 3.5 (adaptive modulation).

Usage, from the folder python/:
    python3 -m ofdmlab.phase3.golden_3_5 --json ../tests/golden/adaptation.json CONFIG.json ...    write inputs and expected values
    python3 -m ofdmlab.phase3.golden_3_5 --check ../tests/golden/adaptation.json CONFIG.json ...   compare a golden file with this code
    python3 -m ofdmlab.phase3.golden_3_5 --text python.txt CONFIG.json ...                         write the comparison format

Only the Python standard library is needed.
"""
import argparse
import json
import math
import random

from ..adaptation import ORDERS, ber, decide_modulation, effective_snr_db, snr_db_for_ber, thresholds
from ..awgn import theory_ber, theory_ber_by_levels
from ..phase2.golden_2_3 import same
from ..simulation import simulate
from .chain import require

LIMITS = [14.4, 21.22, 27.29]
SHOWN_DB = 30.0         # larger effective SNRs of a simulation are written as 30: the BER of QPSK is close to the
                        # smallest number of a double there, and the last digits would depend on the computer


def self_check():
    for m, expected in zip(ORDERS, (7.8270e-4, 5.8993e-2, 1.5255e-1)):
        require(abs(theory_ber(m, 10.0) / expected - 1) < 1e-4, "f_M at 10 dB")
        for snr in range(-10, 21, 5):
            a, b = theory_ber(m, snr), theory_ber_by_levels(m, snr)
            require(b < 1e-9 or abs(a / b - 1) < 1e-6, "f_M calculated in two ways")
    require(all(abs(a - b) < 1e-4 for a, b in zip(thresholds(0.1, 3.0, 1040), (14.4009, 21.2174, 27.2930))), "thresholds")
    half = [10.0] * 8 + [100.0] * 8
    require(all(abs(effective_snr_db(m, half) - e) < 1e-3 for m, e in zip(ORDERS, (10.524, 11.893, 13.981))), "effective SNR")


def snr_sets():
    """(name, linear SNRs). Short decimal numbers."""
    gen = random.Random(35)
    sets = [("equal", [round(10 ** 1.7, 6)] * 16), ("half_10_20", [10.0] * 8 + [100.0] * 8),
            ("half_15_25", [round(10 ** 1.5, 6)] * 8 + [round(10 ** 2.5, 6)] * 8),
            ("one_zero", [100.0] * 15 + [0.0]), ("all_zero", [0.0] * 4), ("very_low", [1e-5] * 4),
            ("very_high", [1e30] * 4), ("one_value", [25.0])]
    for i in range(12):
        mean = 10 ** (gen.uniform(5, 30) / 10)
        sets.append((f"fading_{i}", [round(gen.expovariate(1 / mean), 4) for _ in range(60)]))
    return sets


def policy_cases():
    """(name, thresholds, hysteresis, effective SNRs (QPSK, 16-QAM, 64-QAM) of every frame)."""
    gen = random.Random(36)
    same_for_all = lambda values: [[v] * 3 for v in values]
    whole = [14.0, 21.0, 27.0]
    walk, value = [], 20.0
    for _ in range(300):
        value = min(max(value + gen.gauss(0.0, 1.5), 8.0), 34.0)
        walk.append([round(value + gen.uniform(0.0, 1.0), 3), round(value, 3), round(value + gen.uniform(0.0, 1.0), 3)])
    return [("example", LIMITS, 1.0, same_for_all([20.0, 21.5, 22.3, 21.3, 21.1, 28.4, 27.4, 27.0, 10.0])),
            ("exact_limits", whole, 1.0, same_for_all([22.0, 21.0, 28.0, 27.0, 26.9375, 21.0, 14.0, 0.0, 28.0, 21.0])),
            ("skip_16qam", whole, 1.0, [[30.0, 21.5, 28.5], [30.0, 21.5, 26.0], [30.0, 20.0, 28.0], [30.0, 20.0, 26.0]]),
            ("no_hysteresis", LIMITS, 0.0, same_for_all([21.22, 21.21, 27.29, 27.28, 21.0])),
            ("random_walk", LIMITS, 1.0, walk), ("random_walk_no_hysteresis", LIMITS, 0.0, walk)]


def build(paths):
    grid = {m: [s / 2 for s in range(-60, 101) if theory_ber(m, s / 2) > 1e-300] for m in ORDERS}
    data = {"activity": "3.5",
            "ber": [{"modulation": m, "snr_db": s, "ber": theory_ber(m, s)} for m in ORDERS for s in grid[m]],
            "inverse": [{"modulation": m, "ber": b, "snr_db": snr_db_for_ber(m, b)} for m in ORDERS
                        for b in (0.6, 0.499, 0.3, 0.1, 0.01, 1e-3, 1e-4, 1e-6, 1e-12, 1e-50, 1e-200, 0.0)],
            "thresholds": [{"target_per": p, "margin_db": d, "packet_bits": n, "thresholds_db": thresholds(p, d, n)}
                           for p, d, n in ((0.1, 0.0, 1040), (0.1, 3.0, 1040), (0.01, 2.0, 1040), (0.5, -1.0, 256))],
            "effective": [{"name": n, "snr": v, "effective_db": [effective_snr_db(m, v) for m in ORDERS]}
                          for n, v in snr_sets()],
            "policy": []}
    for name, limits, hysteresis, values in policy_cases():
        state, decisions, rules = 0, [], []
        for v in values:
            state, rule = decide_modulation(state, v, limits, hysteresis)
            decisions.append(ORDERS[state])
            rules.append(rule)
        data["policy"].append({"name": name, "thresholds_db": limits, "hysteresis_db": hysteresis, "effective_db": values,
                               "decisions": decisions, "rules": rules})
    example = data["policy"][0]
    require(example["decisions"] == [4, 4, 16, 16, 4, 64, 64, 16, 4] and example["rules"] == [2, 2, 1, 2, 3, 1, 2, 3, 3],
            "example of the decision rule")
    require(all(set(c["rules"]) == {1, 2, 3} for c in data["policy"][4:]), "every rule is used")
    runs, seen = {}, set()
    for path in paths:
        traces = []
        config, rows = simulate(path, traces)
        runs[config["profile"]] = [{"modulation": [m for m, _ in t], "effective_db": [[min(v, SHOWN_DB) for v in e] for _, e in t]}
                                  for t in traces]
        seen |= {m for t in traces for m, _ in t}
    require(not paths or seen == set(ORDERS), "every modulation is used")
    data["runs"] = runs
    return data


def to_text(data):
    lines = [f"ber {x['modulation']} {i} {math.log10(x['ber'])!r}" for i, x in enumerate(data["ber"])]
    lines += [f"inverse {x['modulation']} {i} {x['snr_db']!r}" for i, x in enumerate(data["inverse"])]
    line = lambda *fields: lines.append(" ".join(f if isinstance(f, str) else repr(f) for f in fields))
    for i, x in enumerate(data["thresholds"]):
        line("threshold", i, *x["thresholds_db"])
    for x in data["effective"]:
        line("effective", x["name"], *x["effective_db"])
    for x in data["policy"]:
        for i, m in enumerate(x["decisions"]):
            line("policy", x["name"], i, m)
    for name, points in data["runs"].items():
        for p, point in enumerate(points):
            for f, (m, e) in enumerate(zip(point["modulation"], point["effective_db"])):
                line("frame", name, p, f, m)
                line("quality", name, p, f, *e)
    return "\n".join(lines) + "\n"


def main():
    parser = argparse.ArgumentParser(description="Reference data for activity 3.5")
    parser.add_argument("configs", nargs="*")
    parser.add_argument("--json")
    parser.add_argument("--check")
    parser.add_argument("--text")
    args = parser.parse_args()
    self_check()
    data = build(args.configs)
    if args.json:
        with open(args.json, "w", encoding="ascii", newline="\n") as f:
            f.write(json.dumps(data).replace("], [", "],\n[").replace("}, {", "},\n{") + "\n")
    if args.check:
        with open(args.check, encoding="ascii") as f:
            require(same(json.load(f), data), f"{args.check} agrees with the Python code")
    if args.text:
        with open(args.text, "w", encoding="ascii", newline="\n") as f:
            f.write(to_text(data))
    print("Python self-check passed: error rates in two ways, thresholds, effective SNR, example of the decision rule")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
