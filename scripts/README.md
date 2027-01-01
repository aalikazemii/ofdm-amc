# Scripts

All scripts are started from the root folder of the repository, and their results are written to `results/`, which is not part of the repository.

## Main scripts

| Script | What it does | Needs |
|---|---|---|
| `scripts/check_all.sh` | Configures, builds and tests every preset with warnings as errors. | None |
| `scripts/run_all.sh` | Simulates the project, evaluates the results and compares them with `data/campaign/`; `--quick` runs a short test and `--store` writes new files. | Matplotlib (for figures) |
| `scripts/validate_tests.py` | Checks that tests are registered, documented and valid; `--run` also runs `ctest`. | None |

## Phase 1

| Script | What it does | Needs |
|---|---|---|
| `scripts/phase1/mutation_test.sh` | Breaks one line at a time, rebuilds and runs the tests, then restores the file. | Clean Git working tree |

## Phase 2

| Script | What it does | Needs |
|---|---|---|
| `scripts/phase2/compare_2_1.sh` | Compares the C++ and Python versions of the bit source, packets and CRC. | None |
| `scripts/phase2/compare_2_2.sh` | Compares the C++ and Python versions of the mapper and demapper. | None |
| `scripts/phase2/compare_2_3.sh` | Compares the C++ and Python versions of the OFDM transmitter. | None |
| `scripts/phase2/compare_2_4.sh` | Compares the C++ and Python versions of the OFDM receiver and loop-back. | None |
| `scripts/phase2/compare_2_5.sh` | Compares the C++ and Python versions of the AWGN channel, SNR convention and overhead, and the BER with theory. | None |
| `scripts/phase2/compare_2_6.sh` | Compares the C++ and Python versions of the fading channel, and the channel statistics with theory. | None |
| `scripts/phase2/compare_2_7.sh` | Compares complete simulations with Python and checks the command-line tool. | None |
| `scripts/phase2/run_awgn.sh` | Runs the AWGN sweeps, compares them with theory and draws the figure. | Matplotlib |
| `scripts/phase2/dp2_gate.sh` | Runs all checks of decision point DP2 and prints the checklist. | Clean Git working tree |

## Phase 3

| Script | What it does | Needs |
|---|---|---|
| `scripts/phase3/compare_3_1.sh` | Compares the C++ and Python versions of perfect CSI. | None |
| `scripts/phase3/compare_3_2.sh` | Compares the C++ and Python versions of LS estimation. | None |
| `scripts/phase3/compare_3_3.sh` | Compares the C++ and Python versions of the noise variance and equalisers, and the fading simulations. | None |
| `scripts/phase3/compare_3_5.sh` | Compares the C++ and Python versions of adaptive modulation. | None |
| `scripts/phase3/check_awgn_unchanged.sh` | Repeats the Phase 2 AWGN sweeps and compares the files byte by byte with the files in tag `v0.2-core`. | None |
| `scripts/phase3/run_calibration.sh` | Simulates the margins and selects the smallest margin that meets the PER limit; `check` uses existing results. | None |
| `scripts/phase3/run_dp3.sh` | Runs the DP3 simulations, compares them with theory and draws the figures; `check` uses existing results. | Matplotlib (for figures) |
| `scripts/phase3/dp3_gate.sh` | Runs all checks of decision point DP3 and prints the checklist. | Clean Git working tree |
| `scripts/phase3/run_dp4.sh` | Runs the DP4 simulations, evaluates them and draws the figures; `check` uses existing results. | Matplotlib (for figures) |
| `scripts/phase3/dp4_gate.sh` | Runs all checks of decision point DP4 and prints the checklist. | Clean Git working tree |

## Phase 4

| Script | What it does | Needs |
|---|---|---|
| `scripts/phase4/crosscheck.sh` | Compares the C++ program with the independent NumPy simulation; `--errors` checks that deliberate errors are found. | NumPy and SciPy; results of `scripts/phase3/run_dp3.sh` and `scripts/phase3/run_dp4.sh` |
| `scripts/phase4/dp5_gate.sh` | Runs all checks of decision point DP5 and prints the checklist. | Clean Git working tree; results of `scripts/run_all.sh` and the Phase 3 baseline; NumPy and SciPy |
| `scripts/phase4/profile.sh` | Measures where the time goes and evaluates the measurements. | Clean Git working tree; Valgrind |
