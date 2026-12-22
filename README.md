# ofdm-amc

OFDM-based wireless link-level simulator with adaptive modulation. The project provides the
`ofdm_core` library (PHY, channel, receiver, link adaptation, metrics) and the `ofdm_sim`
command-line front end.

**Status: Phase 1 is complete; the simulation itself follows in Phase 2.** The frozen
interfaces, the unitary PocketFFT engine, the deterministic RNG, configuration loading/validation,
the frame layout with PN9 pilots, the 3GPP power-delay profiles, the workspace and the `LinkSimulator`
dependency-injection constructor are implemented. QAM mapping, OFDM modulation, channel
convolution, estimation, equalisation, CQI and the adaptation policy are declared but implemented
in later phases; `LinkSimulator::runPoint` is declared only.

## Build and test

```sh
cmake --preset debug   && cmake --build --preset debug   && ctest --preset debug
cmake --preset release && cmake --build --preset release && ctest --preset release
cmake --preset asan    && cmake --build --preset asan    && ctest --preset asan
```

or run every preset with `scripts/check_all.sh` (configured with `-DOFDM_WARNINGS_AS_ERRORS=ON`).

| Preset | Compiler | Configuration |
|---|---|---|
| `debug` | GCC (`g++`) | Debug |
| `release` | GCC (`g++`) | Release |
| `asan` | GCC (`g++`) | Debug with ASan/UBSan |
| `clang-release` | Clang (`clang++`) | Release |
| `clang-asan` | Clang (`clang++`) | Debug with ASan/UBSan |

Verified on GCC 13.3.0 and Clang 18.1.3 with `-DOFDM_WARNINGS_AS_ERRORS=ON`: all five presets
build warning-free and pass 77/77 tests. See `docs/PHASE1_DOCUMENTATION.md` for the full
implementation and verification record, `docs/README.md` for the documentation index, and
`docs/PHASE2_PLAN.md` for the superseded Phase 2 draft.

## `ofdm_sim` usage

```text
ofdm_sim --config <file.json> [--describe | --validate-only]
```

- `--describe` prints the derived configuration (FFT size, frame timing, pilot/data/null counts,
  efficiency, channel and per-modulation goodput/spectral efficiency).
- `--validate-only` validates the configuration and prints `OK: <profile>`.
- With neither flag the tool behaves like `--describe` and then notes that the simulation engine
  arrives in Phase 2.

Exit codes: `0` success, `1` configuration error (message starts with the rule ID, e.g. `[V10]`),
`2` command-line usage error.

## Directory layout

| Path | Contents |
|---|---|
| `include/ofdm/` | Frozen public interfaces, grouped by module |
| `src/` | Phase 1 implementations and the CLI |
| `configs/` | `default.json` and `demo.json` profiles |
| `tests/` | GoogleTest unit tests, CLI tests, golden output and negative fixtures |
| `docs/README.md` | Documentation index |
| `docs/assumptions.md` | Normative assumptions and conventions |
| `docs/spec/` | Implementation specification Rev. 1.3 (`.tex`, `.pdf`) |
| `docs/reports/` | Phase 1 completion report Rev. 2.0 (`.tex`, `.pdf`) |
| `docs/archive/` | Superseded Phase 1 completion report |
| `docs/plan/` | Planning package Rev. 1.0, implementation brief and Git finalization instructions |
| `docs/PHASE1_DOCUMENTATION.md` | Consolidated Phase 1 implementation and verification record |
| `docs/PROJECT_FILES.md` | One-line-per-file repository inventory |
| `docs/PHASE2_PLAN.md` | Superseded draft plan for the next phase |
| `cmake/Dependencies.cmake` | Pinned FetchContent dependencies with SHA256 hashes |
| `cmake/RunAndCheck.cmake` | Generic CLI test checker (exit code and output) |
| `scripts/check_all.sh` | Configure, build and test all presets |
| `scripts/verify_phase1.py` | Independent Phase 1 acceptance check |
| `scripts/validate_tests.py` | Test-suite wiring and documentation validator |
| `scripts/mutation_test.sh` | Deliberate-error mutation test |

## Conventions summary

The DFT is unitary in both directions: `X[k] = N^(-1/2) Σ x[n] e^(-j2πkn/N)` and
`x[n] = N^(-1/2) Σ X[k] e^(+j2πkn/N)`, so Parseval holds and white noise has the same variance in
time and frequency. SNR is defined as Es/N0 per data subcarrier with unit-energy symbols, so the
noise variance per time sample and per subcarrier is `σ² = 10^(-SNR_dB/10)`; because `N-K` bins are
empty, the time-domain SNR is `(K/N)·Es/N0`.

See `docs/assumptions.md` for the full frozen baseline.
