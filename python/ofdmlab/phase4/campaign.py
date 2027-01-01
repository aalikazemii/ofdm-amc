"""Activity 4.2: the final set of simulations. Used by scripts/run_all.sh.

  python3 -m ofdmlab.phase4.campaign run [--quick]     all simulations that are missing or out of date
  python3 -m ofdmlab.phase4.campaign report            tables of the groups C5 and C6
  python3 -m ofdmlab.phase4.campaign store             copy the CSV files to data/campaign/ and write the check sums
  python3 -m ofdmlab.phase4.campaign verify            compare the results with data/campaign/

Groups: C1 AWGN, C2 estimation and equalisers (DP3), C3 calibration of the margin, C4 adaptive against fixed
modulation (DP4), C5 speed of the channel, C6 hysteresis.
Exit code: 0 = correct, 1 = results differ, 2 = could not run. Only the Python standard library is needed.
"""
import argparse
import concurrent.futures
import copy
import csv
import glob
import hashlib
import json
import math
import os
import shutil
import subprocess
import sys
import time

from ..phase3 import dp4_runs

PROGRAMS = "build/release"
DATA = "data/campaign"
SOURCES = ["CMakeLists.txt", "CMakePresets.json", "cmake", "include", "src", "tests/tools/phase3"]
EXTRA = {f"doppler_{f}hz": (20270700 + i, [25.0, 30.0, 5.0], 40000, {"channel": {"doppler_hz": float(f)}})
         for i, f in enumerate((10, 30, 70, 150, 300), 1)}
EXTRA.update({f"hysteresis_{h}db": (20270710 + h, [20.0, 30.0, 5.0], 40000, {"link_adaptation": {"hysteresis_db": float(h)}})
              for h in range(4)})
COUNTERS = ("frames", "bits", "bit_errors", "packets", "packet_errors", "frames_qpsk", "frames_16qam", "frames_64qam",
            "modulation_changes")


class Run:
    """One program call that creates one CSV file."""

    def __init__(self, folder, name, config=None, program="ofdm_sim"):
        self.folder, self.name, self.config, self.program = folder, name, config, program
        self.csv = os.path.join(folder, name + ".csv")

    def frames(self):
        if self.config is None:
            return 75000
        start, stop, step = self.config["sweep"]["snr_db"]
        adaptive = self.config["link_adaptation"]["policy"] == "threshold"
        return (round((stop - start) / step) + 1) * self.config["sweep"]["max_frames"] * (5 if adaptive else 1)


def read(path):
    with open(path, encoding="utf-8") as f:
        return json.load(f)


def extra_config(default, name, folder):
    seed, sweep, frames, changes = EXTRA[name]
    config = copy.deepcopy(default)
    config.update(profile=name, seed=seed, output={"dir": folder})
    for section, values in changes.items():
        config[section].update(values)
    config["sweep"] = {"snr_db": sweep, "min_packet_errors": 1, "min_frames": frames, "max_frames": frames}
    return config


def all_runs(quick):
    base = "results/quick/" if quick else "results/"
    default, runs = read("configs/default.json"), []
    for pattern, group in (("configs/awgn_*.json", "dp2"), ("configs/phase3/dp3_*.json", "dp3"),
                           ("configs/phase3/calibration_*.json", "calibration")):
        for path in sorted(glob.glob(pattern)):
            config = read(path)
            runs.append(Run(base + group, config["profile"], config))
    runs.append(Run(base + "dp3", "estimation_mse", None, "estimation_mse"))
    for name in dp4_runs.runs():
        config = dp4_runs.config_of(default, name, base + "dp4")
        runs.append(Run(base + "dp4", name, config))
        if name.startswith("study_"):
            runs.append(Run(base + "dp4", name + "_quality", config, "adaptation_study"))
    runs += [Run(base + "extra", name, extra_config(default, name, base + "extra")) for name in EXTRA]
    for run in runs:
        if run.config is not None:
            run.config["output"] = {"dir": run.folder}
            if quick:
                few = max(2, run.config["sweep"]["max_frames"] // 2000)
                run.config["sweep"].update(min_packet_errors=1, min_frames=few, max_frames=few)
    return runs


def program_key():
    """Identifies the source code of the programs. Documentation and Python files do not change it."""
    dirty = subprocess.run(["git", "status", "--porcelain", "--"] + SOURCES, capture_output=True, text=True, check=True).stdout
    if dirty:
        raise SystemExit("ERROR: uncommitted changes in the source code:\n" + dirty)
    listing = subprocess.run(["git", "ls-files", "-s", "--"] + SOURCES, capture_output=True, check=True).stdout
    return hashlib.sha256(listing).hexdigest()


def execute(run, key):
    """Returns 'kept', 'finished' or an error text. The stamp is written last, so an interrupted run is repeated."""
    text = json.dumps(run.config, indent=2) + "\n"
    stamp = os.path.join(run.folder, "stamps", run.name)
    want = hashlib.sha256((key + run.program + text).encode()).hexdigest()
    if os.path.isfile(run.csv) and os.path.isfile(stamp):
        with open(stamp, encoding="ascii") as f:
            saved = f.read().split()
        if saved == [want, digest(run.csv)]:
            return "kept"
    if os.path.isfile(stamp):
        os.remove(stamp)
    command = [os.path.join(PROGRAMS, run.program)]
    if run.config is not None:
        path = os.path.join(run.folder, "configs", run.name + ".json")
        with open(path, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
        command += ["--config", path] if run.program == "ofdm_sim" else [path]
    with open(os.path.join(run.folder, run.name + ".log"), "w", encoding="utf-8") as log:
        if run.program == "ofdm_sim":
            code = subprocess.run(command, stdout=subprocess.DEVNULL, stderr=log).returncode
        else:
            with open(run.csv, "w", encoding="ascii") as out:
                code = subprocess.run(command, stdout=out, stderr=log).returncode
    if code != 0:
        return f"FAILED, see {log.name}"
    with open(stamp, "w", encoding="ascii") as f:
        f.write(f"{want} {digest(run.csv)}\n")
    return "finished"


def digest(path):
    with open(path, "rb") as f:
        return hashlib.sha256(f.read()).hexdigest()


def run_all(quick, jobs):
    runs, key = sorted(all_runs(quick), key=Run.frames, reverse=True), program_key()
    for folder in {r.folder for r in runs}:
        for sub in ("configs", "stamps"):
            os.makedirs(os.path.join(folder, sub), exist_ok=True)
    begin, kept, failed = time.time(), 0, 0
    with concurrent.futures.ThreadPoolExecutor(jobs) as pool:
        tasks = {pool.submit(execute, r, key): r for r in runs}
        for i, task in enumerate(concurrent.futures.as_completed(tasks), 1):
            result = task.result()
            kept += result == "kept"
            failed += result.startswith("FAILED")
            if result != "kept" and (not quick or result != "finished"):
                print(f"  {i:>3} / {len(runs)}  {tasks[task].csv}: {result}", flush=True)
    print(f"{len(runs)} runs: {len(runs) - kept - failed} simulated, {kept} already present, {failed} failed,"
          f" {(time.time() - begin) / 60:.1f} minutes with {jobs} processes")
    if quick and not failed:
        for run in runs:
            if run.program == "ofdm_sim":
                start, stop, step = run.config["sweep"]["snr_db"]
                with open(run.csv, encoding="ascii", newline="") as f:
                    if len(list(csv.DictReader(f))) != round((stop - start) / step) + 1:
                        print(f"ERROR: {run.csv}: wrong number of rows")
                        failed += 1
    return 2 if failed else 0


def report():
    def show(title, names, label):
        print(f"\n{title}\n{label:>14}{'SNR (dB)':>10}{'PER':>9}{'Goodput':>13}{'Changes':>10}   Share QPSK / 16 / 64 (%)")
        for name in names:
            with open(f"results/extra/{name}.csv", encoding="ascii", newline="") as f:
                for r in csv.DictReader(f):
                    r = {k: float(v) for k, v in r.items()}
                    share = " / ".join(f"{100 * r[k] / r['frames']:.0f}" for k in ("frames_qpsk", "frames_16qam", "frames_64qam"))
                    print(f"{name.split('_')[1]:>14}{r['snr_db']:>10g}{100 * r['per']:>8.2f}%{r['goodput_bps'] / 1e6:>8.2f} Mb/s"
                          f"{1000 * r['modulation_changes'] / r['frames']:>10.1f}   {share}")
    print("Additional simulations, EPA, adaptive modulation. They have no limit.")
    show("C5: speed of the channel (Doppler frequency)", [n for n in EXTRA if n.startswith("doppler")], "Doppler")
    show("C6: hysteresis, 70 Hz", [n for n in EXTRA if n.startswith("hysteresis")], "Hysteresis")
    print("\nChanges: changes of the modulation for each 1000 frames")
    return 0


def stored(run):
    return os.path.join(DATA, os.path.basename(run.folder), run.name + ".csv")


def store():
    runs = all_runs(False)
    missing = [r.csv for r in runs if not os.path.isfile(r.csv)]
    if missing:
        print("ERROR: missing result files:", *missing, sep="\n  ")
        return 2
    for run in runs:
        os.makedirs(os.path.dirname(stored(run)), exist_ok=True)
        shutil.copyfile(run.csv, stored(run))
    lines = sorted(f"{digest(stored(r))}  {os.path.relpath(stored(r), DATA)}\n" for r in runs)
    lines.sort(key=lambda line: line.split()[1])
    with open(os.path.join(DATA, "SHA256SUMS"), "w", encoding="ascii", newline="\n") as f:
        f.writelines(lines)
    print(f"{len(runs)} files copied to {DATA}/, check sums in {DATA}/SHA256SUMS")
    return 0


def only_rounding(a, b):
    """Equal texts and counters; other numbers within a relative difference of 1e-9."""
    with open(a, encoding="ascii", newline="") as f, open(b, encoding="ascii", newline="") as g:
        x, y = list(csv.reader(f)), list(csv.reader(g))
    if len(x) != len(y) or not x or x[0] != y[0] or any(len(r) != len(s) for r, s in zip(x, y)):
        return False
    for r, s in zip(x[1:], y[1:]):
        for name, u, v in zip(x[0], r, s):
            if u != v and (name in COUNTERS or name in ("quality", "profile", "pilot_spacing")
                           or not math.isclose(float(u), float(v), rel_tol=1e-9)):
                return False
    return True


def verify():
    try:
        with open(os.path.join(DATA, "SHA256SUMS"), encoding="ascii") as f:
            sums = {name: value for value, name in (line.split() for line in f)}
    except OSError:
        print(f"ERROR: {DATA}/SHA256SUMS is missing. Create it with: scripts/run_all.sh --store")
        return 2
    runs = all_runs(False)
    names = {os.path.relpath(stored(r), DATA): r for r in runs}
    if set(names) != set(sums):
        print("ERROR: SHA256SUMS does not contain exactly the files of the campaign:", sorted(set(names) ^ set(sums)))
        return 1
    identical, rounding, different = 0, [], []
    for name, run in names.items():
        if digest(stored(run)) != sums[name]:
            different.append(name + " (stored file changed)")
        elif not os.path.isfile(run.csv):
            different.append(name + " (no result)")
        elif digest(run.csv) == sums[name]:
            identical += 1
        elif only_rounding(run.csv, stored(run)):
            rounding.append(name)
        else:
            different.append(name)
    print(f"{identical} of {len(names)} files identical")
    if rounding:
        print("Equal counters, but different last digits (another compiler or mathematical library):", *rounding, sep="\n  ")
    if different:
        print("DIFFERENT:", *different, sep="\n  ")
    print("CAMPAIGN: " + ("RESULTS DIFFER" if different else "REPRODUCED" if not rounding else "REPRODUCED, EXCEPT ROUNDING"))
    return 1 if different else 0


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("command", choices=("run", "report", "store", "verify"))
    parser.add_argument("--quick", action="store_true")
    parser.add_argument("--jobs", type=int, default=max(1, (os.cpu_count() or 2) // 2))
    args = parser.parse_args()
    if args.command == "run":
        return run_all(args.quick, args.jobs)
    return {"report": report, "store": store, "verify": verify}[args.command]()


if __name__ == "__main__":
    sys.exit(main())
