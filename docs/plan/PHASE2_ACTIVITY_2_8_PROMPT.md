# Task: prepare activity 2.8 (AWGN validation and the DP2 gate)

**Repository:** `~/fara/ofdm-amc` (WSL Ubuntu 24.04, C++20)
**Roadmap:** Phase 2, WBS 2.8, 4 hours, Day 12
**Result:** the three AWGN sweeps down to BER `1e-5`, their comparison with theory (AC-4), a figure, the first runtime measurement, and one script that checks the whole decision point DP2.

The configurations, the checks and the figure are supplied. Your work is small: one correction in the progress output, three tests, running everything, and a report. Do not start Phase 3: no estimation, no equaliser, no adaptive modulation. Do not optimise the code.

---

## 1. Rules

1. **Do not change** any public header, any file in `python/ofdmlab/`, `tests/golden/`, `configs/awgn_*.json`, or the supplied scripts. You may read all of them.
2. **The limit of ±0.2 dB, the seeds, the SNR points and the stop rule are fixed.** If the gate fails, do not change them. Look for the cause in the C++ code with the table in Section 5, and report it.
3. Work on the branch `feat/2.8-awgn-gate`. Do not merge, tag or push. Do not use `git add -A`.
4. Every commit must build without warnings and pass its tests, with warnings as errors.
5. When you report, `git status --short` must be empty. The folders `results/` and `.venv/` must not be committed.

---

## 2. Before you start

```bash
cd ~/fara/ofdm-amc
git status --short --branch
ls src/sim/monte_carlo_runner.cpp                  # activity 2.7 must be on main
ls configs/awgn_{qpsk,16qam,64qam}.json python/requirements.txt \
   python/ofdmlab/{awgn_gate,plot_awgn}.py scripts/{run_awgn,dp2_gate}.sh
git check-ignore results .venv                     # must print both names
```

- The current branch must be `main`, and activity 2.7 must be merged. Otherwise stop and report it.
- Allowed new files: those of the second `ls` command and this file in `docs/plan/`. If anything else is modified or untracked, stop and report the names.
- If `.venv` is not ignored, add `.venv/` to `.gitignore` in the first commit.

```bash
git switch -c feat/2.8-awgn-gate
```

First commit, supplied files unchanged: `test: add AWGN sweeps, comparison with theory and DP2 gate script`

---

## 3. Work

### 3.1 Correct the progress output

`ofdm_sim` prints the SNR of the first point as `4 dB`, but from the second point on as `7.00e+00 dB`. The reason: `std::scientific` stays active in `std::cerr`. Print every line in the form

```
[2/4] SNR 7 dB: 5 frames, BER 1.50e-02, PER 1.00e+00
```

for example by building the line in its own string stream. Nothing else in the behaviour changes.

### 3.2 Tests

With the existing helper for command-line tests:

| Test | Expected |
|---|---|
| `cli_run_progress` | `tests/golden/run/run_demo_qpsk.json`: exit code 0, `stderr` contains `[2/4] SNR 7 dB: 5 frames` |
| `cli_validate_awgn_qpsk`, `cli_validate_awgn_16qam`, `cli_validate_awgn_64qam` | `--validate-only` with the three new configurations: exit code 0 |

Commit: `fix(cli): keep the SNR format in the progress output` (with these tests)

### 3.3 Figure

```bash
python3 -m venv .venv
.venv/bin/pip install -r python/requirements.txt
```

If the installation fails, continue without the figure and report the message. The gate does not depend on it. Do not install anything outside `.venv`, and do not use `sudo`.

### 3.4 Program version

The file `<profile>_run.json` contains `program_version`. After a new commit, `cmake --preset release` followed by a build must update it to the output of `git describe --always --dirty --tags`. Check this. If the old value stays, correct the CMake code and add this to the second commit.

---

## 4. Run the gate

Commit everything first, then:

```bash
scripts/run_awgn.sh                # about one minute or less; must end with AWGN GATE PASSED
scripts/dp2_gate.sh                # several minutes; must end with DP2: PASSED
```

`dp2_gate.sh` stops if the working tree is not clean, because the result must belong to one commit. It runs all tests, all comparisons and the three sweeps, and prints the items G1 to G9.

Look at `results/dp2/awgn_ber_per.png`: every marker must lie on its line.

Update `README.md` (how to run the AWGN sweeps and the gate) and `docs/README.md`. Commit: `docs: describe the AWGN sweeps and the DP2 gate`. After this commit, run `scripts/dp2_gate.sh` once more, so that the reported result belongs to the last commit.

---

## 5. If the gate fails

| Observation | Likely cause |
|---|---|
| all modulations shifted by 3.01 dB | noise variance per component wrong |
| shifted by 1.07 dB | noise calculated from the signal power |
| shifted by about 0.30 dB | energy of the prefix included |
| BER correct, PER wrong | packet borders or padding |
| one point slightly outside, all others good | report it; do not change the seed |
| `TOO FEW ERRORS` | stop rule or `max_frames` |
| G9 fails | program version not updated, see Section 3.4 |

---

## 6. Report to the owner

1. `git log --oneline main..HEAD` and `git status --short`
2. the complete `results/dp2/awgn_gate.txt`
3. the complete `results/dp2/dp2_checklist.txt`
4. the number of tests and the last lines of `check_all.sh`
5. whether the figure was created, and whether all markers lie on their lines
6. the difference of `src/main.cpp`, and of the CMake code if it was changed
7. the time needed, and anything that was unclear or different from this document

Then stop. The owner merges, repeats the gate on `main`, and sets the tag `v0.2-core`.
