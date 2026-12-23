# ofdm-amc

OFDM-based wireless link-level simulator with adaptive modulation. The project provides the
`ofdm_core` library (PHY, channel, receiver, link adaptation, metrics) and the `ofdm_sim`
command-line front end.

**Status: Phase 2 through activity 2.8 is implemented.** The `ofdm_core` library provides
Phase 1 interfaces and engine plus the Phase 2 blocks through activity 2.6 (bit source and
packets, Gray-mapped QAM, OFDM transmitter and receiver, AWGN and TDL channels), activity 2.7
(`LinkSimulator::runPoint`, `MonteCarloRunner`, `ResultWriter`) and activity 2.8 (three AWGN
sweeps down to BER `1e-5`, comparison with theory, figure and the DP2 gate). `ofdm_sim
--config FILE` runs a complete simulation and writes the CSV and JSON result files.

The current Phase 2 runner supports only the AWGN channel with fixed modulation and the Phase 2
placeholder receiver stages (`perfect` estimator, `zf` equalizer, `genie` noise variance).
Channel estimation, equalisation, noise-variance estimation and adaptive modulation are Phase 3
work; configurations requesting those blocks are rejected with a `ConfigError`.

## Build and test

```sh
cmake --preset debug   && cmake --build --preset debug   && ctest --preset debug
cmake --preset release && cmake --build --preset release && ctest --preset release
cmake --preset asan    && cmake --build --preset asan    && ctest --preset asan
```

or run every preset with `scripts/check_all.sh` (configured with `-DOFDM_WARNINGS_AS_ERRORS=ON`).

## AWGN sweeps and the DP2 gate

The three AWGN validation sweeps (QPSK, 16-QAM, 64-QAM down to BER `1e-5`) use the configurations
`configs/awgn_qpsk.json`, `configs/awgn_16qam.json` and `configs/awgn_64qam.json`. To build,
simulate, compare the results with theory and draw the figure:

```sh
scripts/phase2/run_awgn.sh
```

The script writes `results/dp2/awgn_{qpsk,16qam,64qam}.csv`, the matching `*_run.json` files,
`results/dp2/awgn_gate.txt` with the comparison against theory, and
`results/dp2/awgn_ber_per.png`/`.pdf`. It must end with `AWGN GATE PASSED` (all points within
`+-0.2 dB`). The figure needs matplotlib, installed inside the local virtual environment:

```sh
python3 -m venv .venv
.venv/bin/pip install -r python/requirements.txt
```

The figure is optional; the gate result does not depend on it. Set `SIM=path/to/ofdm_sim` to use
an existing binary without rebuilding.

To check the whole decision point DP2 (tests, comparisons with Python for activities 2.1 to 2.7,
the three AWGN sweeps, repeatability, frozen headers and the recorded program version):

```sh
scripts/phase2/dp2_gate.sh
```

The working tree must be clean before this script runs. It takes several minutes, prints the
checklist items G1 to G9 in `results/dp2/dp2_checklist.txt`, and must end with `DP2: PASSED`.

| Preset | Compiler | Configuration |
|---|---|---|
| `debug` | GCC (`g++`) | Debug |
| `release` | GCC (`g++`) | Release |
| `asan` | GCC (`g++`) | Debug with ASan/UBSan |
| `clang-release` | Clang (`clang++`) | Release |
| `clang-asan` | Clang (`clang++`) | Debug with ASan/UBSan |

Verified on GCC 13.3.0 and Clang 18.1.3 with `-DOFDM_WARNINGS_AS_ERRORS=ON`: all five presets
build warning-free and pass the complete test suite. See `docs/archive/phase1/PHASE1_DOCUMENTATION.md`
for the Phase 1 implementation and verification record, `docs/README.md` for the documentation
index, and `docs/archive/phase2/PHASE2_PLAN.md` for the superseded Phase 2 draft.

## `ofdm_sim` usage

```text
ofdm_sim --config <file.json> [--describe | --validate-only]
```

- `--describe` prints the derived configuration (FFT size, frame timing, pilot/data/null counts,
  efficiency, channel and per-modulation goodput/spectral efficiency).
- `--validate-only` validates the configuration and prints `OK: <profile>`.
- With neither flag the tool runs the configured simulation sweep: it checks that the required
  blocks are available, creates `output.dir` and `<profile>.csv`, runs every SNR point with its
  own random stream, prints one progress line per point to `stderr`, writes `<profile>_run.json`,
  and prints the CSV path to `stdout`. For example:

  ```sh
  ./build/release/ofdm_sim --config tests/golden/run/run_demo_qpsk.json
  ```

  In Phase 2 only the AWGN channel with fixed modulation (`channel.type = awgn`,
  `link_adaptation.policy = fixed`, `receiver.estimator = perfect`,
  `receiver.equalizer = zf`, `receiver.noise_variance = genie`) can run; other block settings
  fail with a configuration error naming the unavailable key and value.

Exit codes: `0` success, `1` configuration error (`configuration error: ...`) or output problem
(`output error: ...`), `2` command-line usage error.

## Directory layout

| Path | Contents |
|---|---|
| `include/ofdm/` | Frozen public interfaces, grouped by module |
| `src/` | Phase 1 implementations and the CLI |
| `configs/` | `default.json`, `demo.json` and the `awgn_*.json` sweep profiles |
| `python/` | Shared reference formulas (`python/ofdmlab/`) and Phase 2 gates/plotting (`python/ofdmlab/phase2/`) |
| `tests/` | GoogleTest unit tests, CLI tests, golden output, negative fixtures and Phase 2 dump tools (`tests/tools/phase2/`) |
| `docs/README.md` | Documentation index and old/new path map |
| `docs/assumptions.md` | Normative assumptions and conventions |
| `docs/spec/` | Implementation specification Rev. 1.3 (`.tex`, `.pdf`) |
| `docs/reports/` | Phase 1 completion report Rev. 2.0 (`.tex`, `.pdf`) |
| `docs/plan/phase1/` | Day 5 planning package Rev. 1.0, Phase 1 implementation brief and Git finalization instructions |
| `docs/plan/phase2/` | Phase 2 activity prompts and repository cleanup task brief |
| `docs/archive/phase1/` | Superseded Phase 1 completion report, Phase 1 records and exploratory visualization script |
| `docs/archive/phase2/` | Superseded draft Phase 2 plan |
| `docs/learn/` | Study guide to the Phase 1 codebase |
| `cmake/Dependencies.cmake` | Pinned FetchContent dependencies with SHA256 hashes |
| `cmake/RunAndCheck.cmake` | Generic CLI test checker (exit code and output) |
| `scripts/check_all.sh` | Configure, build and test all presets |
| `scripts/validate_tests.py` | Test-suite wiring and documentation validator |
| `scripts/phase1/verify_phase1.py` | Independent Phase 1 acceptance check |
| `scripts/phase1/mutation_test.sh` | Deliberate-error mutation test |
| `scripts/phase2/run_awgn.sh` | Run the three AWGN sweeps, compare with theory and draw the figure |
| `scripts/phase2/dp2_gate.sh` | Check the whole DP2 decision point (items G1 to G9) |
| `scripts/phase2/compare_2_*.sh` | Compare C++ golden dumps with the Phase 2 Python references |

## Conventions summary

The DFT is unitary in both directions: `X[k] = N^(-1/2) Σ x[n] e^(-j2πkn/N)` and
`x[n] = N^(-1/2) Σ X[k] e^(+j2πkn/N)`, so Parseval holds and white noise has the same variance in
time and frequency. SNR is defined as Es/N0 per data subcarrier with unit-energy symbols, so the
noise variance per time sample and per subcarrier is `σ² = 10^(-SNR_dB/10)`; because `N-K` bins are
empty, the time-domain SNR is `(K/N)·Es/N0`.

See `docs/assumptions.md` for the full frozen baseline.
