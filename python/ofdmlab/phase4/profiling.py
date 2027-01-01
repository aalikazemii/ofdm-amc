"""Activity 4.3: where the time goes. Used by scripts/phase4/profile.sh.

  python3 -m ofdmlab.phase4.profiling configs FOLDER    small configurations for callgrind (64 frames or fewer)
  python3 -m ofdmlab.phase4.profiling collect FOLDER    raw files -> benchmark.csv and environment.json
  python3 -m ofdmlab.phase4.profiling report FOLDER     tables, checks and the figure (if matplotlib is installed)

benchmark.csv: case,measurement,part,repetition,frames,value,unit
  bench      seconds for each part of the program and for LinkSimulator::runPoint ("whole"), from bench_stages
  program    seconds for the whole program ofdm_sim, from its run file
  callgrind  executed instructions, including all called functions
Exit code of report: 0 = all checks passed, 1 = a check failed, 2 = could not run.
"""
import csv
import glob
import json
import os
import platform
import re
import statistics
import subprocess
import sys

CASES = {"profile_adaptive_epa": "P1 adaptive, EPA, 30 dB", "profile_adaptive_eva": "P2 adaptive, EVA, 15-36 dB",
         "profile_fixed_epa": "P3 64-QAM, EPA, 30 dB", "profile_awgn": "P4 64-QAM, AWGN, 24 dB"}
PARTS = ["bits", "mapping", "transmitter", "channel", "noise", "receiver", "estimation", "equaliser", "decision",
         "error_count", "select"]
FUNCTIONS = {"runPoint": r"ofdm::LinkSimulator::runPoint\(", "select": r"ofdm::(ThresholdPolicy|FixedPolicy)::select\(",
             "qamBer": r"ofdm::qamBer\(", "erfc": r"(:|^)_*erfc(@|f64| |$)"}
REPETITIONS, SUM_LIMIT, SPREAD_LIMIT = 10, 0.10, 0.05


def make_configs(folder):
    os.makedirs(os.path.join(folder, "callgrind"), exist_ok=True)
    for name in CASES:
        with open(f"configs/phase4/{name}.json", encoding="utf-8") as f:
            config = json.load(f)
        start, stop, step = config["sweep"]["snr_db"]
        frames = 64 // (round((stop - start) / step) + 1)
        config["sweep"].update(min_frames=frames, max_frames=frames)
        config["output"]["dir"] = os.path.join(folder, "callgrind")
        with open(os.path.join(folder, "callgrind", name + ".json"), "w", encoding="utf-8") as f:
            json.dump(config, f, indent=2)


def output_of(*command):
    return subprocess.run(command, capture_output=True, text=True, check=True).stdout.strip()


def collect(folder):
    rows = []
    for name in CASES:
        repetition = {}
        for path in sorted(glob.glob(f"{folder}/bench/{name}_*.csv")):
            with open(path, encoding="ascii", newline="") as f:
                for r in csv.DictReader(f):
                    repetition[r["part"]] = repetition.get(r["part"], 0) + 1
                    rows.append([name, "bench", r["part"], repetition[r["part"]], r["frames"], r["seconds"], "s"])
        for i, path in enumerate(sorted(glob.glob(f"{folder}/program/{name}_*.json")), 1):
            with open(path, encoding="utf-8") as f:
                run = json.load(f)
            rows.append([name, "program", "whole", i, run["frames"], f"{run['duration_s']:.9f}", "s"])
        with open(f"{folder}/callgrind/{name}.txt", encoding="utf-8", errors="replace") as f:
            text = f.read()
        with open(f"{folder}/callgrind/{name}_run.json", encoding="utf-8") as f:
            frames = json.load(f)["frames"]
        for part, pattern in FUNCTIONS.items():
            values = [0]
            for line in text.splitlines():
                m = re.match(r"\s*([\d,]+) \([ \d.]+%\)\s+(\S.*)", line)
                if m and re.search(pattern, m.group(2)):
                    values.append(int(m.group(1).replace(",", "")))
            rows.append([name, "callgrind", part, 1, frames, max(values), "instructions"])
    with open(f"{folder}/benchmark.csv", "w", encoding="ascii", newline="") as f:
        writer = csv.writer(f, lineterminator="\n")
        writer.writerow(["case", "measurement", "part", "repetition", "frames", "value", "unit"])
        writer.writerows(rows)

    with open("/proc/cpuinfo", encoding="utf-8") as f:
        cpu = re.search(r"model name\s*:\s*(.*)", f.read())
    with open("build/release/CMakeCache.txt", encoding="utf-8") as f:
        cache = dict(re.findall(r"^(\w+):\w+=(.*)$", f.read(), re.M))
    environment = {
        "commit": output_of("git", "describe", "--always", "--dirty", "--tags"),
        "date": output_of("date", "-u", "+%Y-%m-%dT%H:%M:%SZ"),
        "processor": cpu.group(1) if cpu else "unknown", "logical_processors": os.cpu_count(),
        "compiler": output_of(cache["CMAKE_CXX_COMPILER"], "--version").splitlines()[0],
        "options": " ".join((cache.get("CMAKE_CXX_FLAGS", "") + " " + cache["CMAKE_CXX_FLAGS_RELEASE"]).split()),
        "c_library": " ".join(platform.libc_ver()), "kernel": platform.release(),
    }
    with open(f"{folder}/environment.json", "w", encoding="ascii") as f:
        json.dump(environment, f, indent=2)
        f.write("\n")
    return 0


def load(folder):
    data = {}
    try:
        with open(f"{folder}/benchmark.csv", encoding="ascii", newline="") as f:
            for r in csv.DictReader(f):
                data.setdefault((r["case"], r["measurement"], r["part"]), []).append(float(r["value"]) / int(r["frames"]))
    except OSError as error:
        print(f"ERROR: {error}", file=sys.stderr)
        raise SystemExit(2)
    for case in CASES:
        for key in [("program", "whole"), ("bench", "whole")] + [("bench", p) for p in PARTS]:
            if len(data.get((case,) + key, [])) != REPETITIONS:
                print(f"ERROR: {case}, {key}: {REPETITIONS} repetitions expected", file=sys.stderr)
                raise SystemExit(2)
    return data


def spread(values):
    low, _, high = statistics.quantiles(values, n=4, method="inclusive")
    return (high - low) / statistics.median(values)


def figure(folder, times):
    try:
        import matplotlib
    except ImportError:
        print("\nNo figure: matplotlib is not installed")
        return
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    plt.rcParams.update({"font.size": 9, "text.color": "#191919", "axes.edgecolor": "#666666", "pdf.fonttype": 42})
    fig, axes = plt.subplots(1, 4, figsize=(11, 3.6), sharey=True)
    for ax, case in zip(axes, CASES):
        values = [times[case][p] for p in PARTS]
        ax.barh(range(len(PARTS)), values, height=0.65, color=["#257de0"] * (len(PARTS) - 1) + ["#f47230"])
        top = max(values)
        for y, v in enumerate(values):
            ax.text(v + 0.02 * top, y, f"{v:.0f}", va="center")
        ax.set_xlim(0, 1.22 * top)
        ax.set_yticks(range(len(PARTS)), [p.replace("_", " ") for p in PARTS])
        ax.set_title(CASES[case], loc="left", fontsize=9, fontweight="bold")
        ax.set_xticks([])
        ax.tick_params(length=0)
        for side in ("top", "right", "bottom"):
            ax.spines[side].set_visible(False)
    fig.supxlabel("Time for each frame in microseconds (median of 10). Each panel has its own scale.", fontsize=9)
    fig.tight_layout()
    for extension in (".png", ".pdf"):
        fig.savefig(f"{folder}/where_time_goes{extension}", dpi=200)
    print(f"\nFigure: {folder}/where_time_goes.png")


def report(folder):
    data, items = load(folder), []
    with open(f"{folder}/environment.json", encoding="ascii") as f:
        for key, value in json.load(f).items():
            print(f"{key:<20}{value}")
    times = {c: {p: 1e6 * statistics.median(data[c, "bench", p]) for p in PARTS + ["whole"]} for c in CASES}

    print("\nTime for each frame in microseconds and share of the sum (bench_stages, median of 10)")
    print(f"{'':<14}" + "".join(f"{CASES[c][:2]:>16}" for c in CASES))
    total = {c: sum(times[c][p] for p in PARTS) for c in CASES}
    for p in PARTS:
        print(f"{p:<14}" + "".join(f"{times[c][p]:>8.1f}{100 * times[c][p] / total[c]:>6.1f} %" for c in CASES))
    print(f"{'sum':<14}" + "".join(f"{total[c]:>8.1f}{'':8}" for c in CASES))
    print(f"{'runPoint':<14}" + "".join(f"{times[c]['whole']:>8.1f}{'':8}" for c in CASES))

    print("\nWhole program ofdm_sim, 10 runs, frames per second")
    print(f"{'':<28}{'median':>9}{'smallest':>10}{'largest':>9}{'middle half':>13}")
    for c in CASES:
        v = data[c, "program", "whole"]
        print(f"{CASES[c]:<28}{1 / statistics.median(v):>9.0f}{1 / max(v):>10.0f}{1 / min(v):>9.0f}{100 * spread(v):>11.1f} %")

    print("\nInstructions (callgrind), share of runPoint")
    print(f"{'':<28}{'select':>9}{'qamBer':>9}{'erfc':>9}   instructions for each frame")
    for c in CASES:
        base = data[c, "callgrind", "runPoint"][0]
        if base == 0:
            print("ERROR: runPoint was not found in the callgrind output", file=sys.stderr)
            return 2
        shares = [100 * data[c, "callgrind", f][0] / base for f in ("select", "qamBer", "erfc")]
        print(f"{CASES[c]:<28}" + "".join(f"{s:>7.1f} %" for s in shares) + f"   {base / 1e6:.2f} million")

    print("\nHighest possible gain for the whole program")
    print(f"{'':<28}{'select 2 x faster':>19}{'select 3 x faster':>19}{'select without time':>21}")
    for c in list(CASES)[:2]:
        s = times[c]["select"] / total[c]
        print(f"{CASES[c]:<28}" + f"{1 / (1 - s / 2):>17.2f} x{1 / (1 - 2 * s / 3):>17.2f} x{1 / (1 - s):>19.2f} x")

    worst = max(abs(total[c] / times[c]["whole"] - 1) for c in CASES)
    items.append(("Sum of the parts within 10 % of runPoint", worst <= SUM_LIMIT, f"{100 * worst:.1f} %"))
    worst = max(spread(data[c, "program", "whole"]) for c in CASES)
    items.append(("Middle half of the 10 runs within 5 % of the median", worst <= SPREAD_LIMIT, f"{100 * worst:.1f} %"))
    for c in list(CASES)[:2]:
        largest = max(PARTS, key=lambda p: times[c][p])
        items.append((f"{CASES[c][:2]}: select is the largest part", largest == "select",
                      f"{largest}, {100 * times[c][largest] / total[c]:.1f} %"))
    figure(folder, times)
    print("\nSummary")
    for name, ok, text in items:
        print(f"  {'PASS' if ok else 'FAIL':<6}{name:<56}{text}")
    if not items[1][1]:
        print("\nThe times vary too much. Close other programs and repeat the measurement.")
    if not (items[2][1] and items[3][1]):
        print("\nAnother part is larger than select. The plan for activity 4.4 must be changed.")
    ok = all(i[1] for i in items)
    print("\n" + ("PROFILE: COMPLETE" if ok else "PROFILE: CHECK FAILED"))
    return 0 if ok else 1


def main():
    commands = {"configs": make_configs, "collect": collect, "report": report}
    if len(sys.argv) != 3 or sys.argv[1] not in commands:
        print(__doc__, file=sys.stderr)
        return 2
    return commands[sys.argv[1]](sys.argv[2]) or 0


if __name__ == "__main__":
    sys.exit(main())
