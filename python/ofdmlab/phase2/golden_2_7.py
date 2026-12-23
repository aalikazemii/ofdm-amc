"""Reference for activity 2.7 (main loop, metrics, result files).

Usage, from the folder python/:
    python3 -m ofdmlab.phase2.golden_2_7 --write ../tests/golden/run_results.json CONFIG.json ...
    python3 -m ofdmlab.phase2.golden_2_7 --compare RESULT_FOLDER --golden ../tests/golden/run_results.json CONFIG.json ...

Only the Python standard library is needed.
"""
import argparse
import csv
import json
import os

from ..simulation import COLUMNS, COUNTERS, simulate, wilson

LIMIT = 1e-9
RUN_KEYS = ("config", "program_version", "compiler", "start_time", "duration_s", "frames", "frames_per_second")


def require(ok, what):
    if not ok:
        raise SystemExit(f"Python self-check failed: {what}")


def self_check():
    low, high = wilson(30, 1000)
    require(abs(low - 0.02109) < 5e-6 and abs(high - 0.04250) < 5e-6, "Wilson interval for 30 of 1000")
    require(wilson(0, 1000)[0] == 0.0 and abs(wilson(0, 1000)[1] - 0.00383) < 5e-6, "Wilson interval for 0 of 1000")


def reference(paths):
    out = {}
    for path in paths:
        config, rows = simulate(path)
        out[config["profile"]] = rows
    return out


def same(a, b):
    return a.keys() == b.keys() and all(
        len(a[k]) == len(b[k]) and all(abs(x[c] - y[c]) <= 1e-12 * max(1.0, abs(x[c]))
                                       for x, y in zip(a[k], b[k]) for c in COLUMNS) for k in a)


def compare(expected, folder):
    print(f"\n{'Result file':<28}{'Points':>7}{'Frames':>8}{'Bit errors':>12}{'Counters':>10}{'Max rel. error':>16}   Result")
    ok = True
    for name, rows in expected.items():
        path = os.path.join(folder, name + ".csv")
        problem, worst, counters = "", 0.0, True
        try:
            with open(path, encoding="ascii", newline="") as f:
                text = f.read()
            require("\r" not in text, "line ends must be \\n")
            table = list(csv.reader(text.splitlines()))
        except OSError as e:
            table, problem = [], str(e)
        if not problem and (not table or tuple(table[0]) != COLUMNS):
            problem = "wrong header line"
        elif not problem and (len(table) - 1 != len(rows) or any(len(r) != len(COLUMNS) for r in table)):
            problem = f"{len(table) - 1} rows instead of {len(rows)}, or a wrong number of columns"
        if problem:
            print(f"{name:<28}{problem}")
            ok = False
            continue
        for want, line in zip(rows, table[1:]):
            got = dict(zip(COLUMNS, line))
            for c in COLUMNS:
                if c in COUNTERS:
                    if got[c] != str(want[c]):
                        counters = False
                        print(f"  {name}, {want['snr_db']} dB, {c}: Python {want[c]}, C++ {got[c]}")
                else:
                    error = abs(float(got[c]) - want[c]) / max(abs(want[c]), 1e-300)
                    worst = max(worst, 0.0 if float(got[c]) == want[c] else error)
                    if worst >= LIMIT and error == worst:
                        print(f"  {name}, {want['snr_db']} dB, {c}: Python {want[c]!r}, C++ {got[c]}")
        good = counters and worst < LIMIT
        ok = ok and good
        print(f"{name:<28}{len(rows):>7}{sum(r['frames'] for r in rows):>8}{sum(r['bit_errors'] for r in rows):>12}"
              f"{'exact' if counters else 'WRONG':>10}{worst:>16.1e}   {'OK' if good else 'DIFFERENT'}")
        try:
            with open(os.path.join(folder, name + "_run.json"), encoding="utf-8") as f:
                info = json.load(f)
            missing = [k for k in RUN_KEYS if k not in info]
            if missing or info["config"].get("profile") != name or info["frames"] != sum(r["frames"] for r in rows):
                print(f"  {name}_run.json: missing or wrong entries {missing}")
                ok = False
        except (OSError, ValueError) as e:
            print(f"  {name}_run.json: {e}")
            ok = False
    print(f"\n{'ALL RESULT FILES AGREE' if ok else 'RESULT FILES DIFFER'}")
    return 0 if ok else 1


def main():
    parser = argparse.ArgumentParser(description="Reference for activity 2.7")
    parser.add_argument("configs", nargs="+")
    parser.add_argument("--write", help="write the golden file")
    parser.add_argument("--golden", help="existing golden file; must agree with this code")
    parser.add_argument("--compare", help="folder with the result files of ofdm_sim")
    args = parser.parse_args()
    self_check()
    expected = reference(args.configs)
    if args.write:
        with open(args.write, "w", encoding="ascii", newline="\n") as f:
            f.write(json.dumps(expected, indent=1) + "\n")
    if args.golden:
        with open(args.golden, encoding="ascii") as f:
            require(same(json.load(f), expected), f"{args.golden} agrees with the Python code")
    print("Python self-check passed: Wilson interval, golden file")
    return compare(expected, args.compare) if args.compare else 0


if __name__ == "__main__":
    raise SystemExit(main())
