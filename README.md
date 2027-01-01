# OFDM link simulator with adaptive modulation

[![CI](https://github.com/aalikazemii/ofdm-amc/actions/workflows/ci.yml/badge.svg)](https://github.com/aalikazemii/ofdm-amc/actions/workflows/ci.yml)

A link-level simulator in C++20. It sends packets through an OFDM link, counts the errors, and writes the bit error rate (BER), packet error rate (PER), goodput and spectral efficiency to a file. Python is used only for validation and figures.

![BER and PER in AWGN: simulation and theory](docs/images/awgn_ber_per.png)

**Result of Phase 2:** in AWGN, the simulated BER agrees with theory within 0.074 dB at all 41 tested SNR values.

![Goodput of the adaptive link and of the fixed modulations](docs/images/adaptive_goodput.png)

**Result of Phase 3:** on EPA at a mean SNR of 25 to 36 dB, the adaptive link loses at most 9.0 % of the packets (target 10 %), and its goodput is 97 to 112 % of the best fixed modulation.

## Status

| Phase | Content | Status |
|---|---|---|
| 1 | Planning, architecture, FFT, configuration, frame layout | done, [docs/phase1.md](docs/phase1.md) |
| 2 | Packets, QPSK/16-QAM/64-QAM, OFDM, AWGN and fading channel, main loop | done, [docs/phase2.md](docs/phase2.md) |
| 3 | Channel estimation, ZF and MMSE equalisers, adaptive modulation | done, [docs/phase3.md](docs/phase3.md) |
| 4 | Full simulations, profiling, optimisation | in progress |
| 5 | Final report and demonstration | planned |

The simulator can now simulate fading with a fixed modulation or adaptive modulation, using perfect CSI or LS channel estimation, and ZF or MMSE equalisation. `configs/default.json` and `configs/demo.json` can be simulated.

## Quick start

Requirements: Linux, CMake 3.25 or newer, Ninja, and a C++20 compiler (tested with GCC 13.3 and Clang 18.1). The libraries are downloaded automatically at the first build.

```sh
cmake --preset release
cmake --build --preset release
ctest --preset release
```

Show the parameters of a configuration, then run a short simulation:

```sh
build/release/ofdm_sim --config configs/default.json --describe
build/release/ofdm_sim --config configs/awgn_qpsk.json
```

The results are written to the folder given by `output.dir` in the configuration: one CSV file with one line per SNR value, and one JSON file with the settings and the program version.

## Reproduce the results

```sh
scripts/check_all.sh              # build and test with GCC, Clang and the memory checks
scripts/run_all.sh                # all simulations; compares the results with data/campaign/
scripts/run_all.sh --quick        # the same procedure with very few frames (about 1 minute)
scripts/phase4/crosscheck.sh      # comparison with an independent NumPy simulation
scripts/phase4/dp5_gate.sh        # all checks of decision point DP5 (needs a clean Git working tree)
scripts/phase4/profile.sh before  # where the time goes (needs Valgrind and a quiet computer)
scripts/phase2/run_awgn.sh        # simulate the three AWGN curves and compare them with theory
scripts/phase2/dp2_gate.sh        # all checks of Phase 2 (needs a clean Git working tree)
scripts/phase3/compare_3_1.sh     # perfect CSI estimates against Python
scripts/phase3/compare_3_2.sh     # LS estimates and error statistics against Python
scripts/phase3/compare_3_3.sh     # noise variance, equalisers and fading runs against Python
scripts/phase3/compare_3_5.sh     # error rate, thresholds, effective SNR and adaptive runs against Python
scripts/phase3/run_calibration.sh # choose the margin of the adaptive modulation
scripts/phase3/check_awgn_unchanged.sh  # Phase 2 AWGN results stay byte-identical
scripts/phase3/run_dp3.sh         # Phase 3 validation simulations (about 4 million frames)
scripts/phase3/dp3_gate.sh        # all checks of decision point DP3 (needs a clean Git working tree)
scripts/phase3/run_dp4.sh         # comparison of adaptive and fixed modulation (about 7.5 million frames)
scripts/phase3/dp4_gate.sh        # all checks of decision point DP4 (needs a clean Git working tree)
```

Most checks need only Python itself. The figures need Matplotlib, and the independent simulation needs NumPy and SciPy:

```sh
python3 -m venv .venv
.venv/bin/pip install -r python/requirements.txt
```

## Folders

| Path | Contents |
|---|---|
| `include/ofdm/`, `src/` | the library `ofdm_core` and the program `ofdm_sim` |
| `configs/` | simulation settings |
| `tests/` | 272 automated tests, listed in [tests/README.md](tests/README.md) |
| `python/ofdmlab/` | independent Python version of each block, used for comparison |
| `python/crosscheck/` | independent simulation in NumPy, used to check the results of the C++ program |
| `data/campaign/` | results of all simulations, with check sums |
| `data/benchmark/` | speed measurements |
| `scripts/` | build, comparison and validation scripts |
| `docs/` | documentation |

## Documentation

| File | Contents |
|---|---|
| [docs/assumptions.md](docs/assumptions.md) | conventions, default values, assumptions, change log |
| [docs/phase1.md](docs/phase1.md) | everything about Phase 1 |
| [docs/phase2.md](docs/phase2.md) | everything about Phase 2 |
| [docs/phase3.md](docs/phase3.md) | everything about Phase 3 |
| [docs/specification.pdf](docs/specification.pdf) | all equations and rules |

Libraries and their licences are listed in [THIRD_PARTY.md](THIRD_PARTY.md).
