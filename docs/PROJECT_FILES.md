# Project File Inventory

## Repository tree

```text
ofdm-amc/
├── .clang-format
├── .github/workflows/ci.yml
├── .gitignore
├── CMakeLists.txt
├── CMakePresets.json
├── README.md
├── THIRD_PARTY.md
├── cmake/
│   ├── Dependencies.cmake
│   └── RunAndCheck.cmake
├── configs/
│   ├── default.json
│   └── demo.json
├── docs/
│   ├── PHASE1_CLOSEOUT_REPORT.md
│   ├── PHASE1_DOCUMENTATION.md
│   ├── PHASE2_PLAN.md
│   ├── PROJECT_FILES.md
│   └── assumptions.md
├── include/ofdm/
│   ├── channel/ ichannel.hpp pdp.hpp
│   ├── core/ config.hpp conventions.hpp rng.hpp types.hpp workspace.hpp
│   ├── dsp/ ifft_engine.hpp pocketfft_engine.hpp
│   ├── link/ feedback_channel.hpp icqi_estimator.hpp ilink_adaptation_policy.hpp
│   ├── phy/ frame_layout.hpp imodulator.hpp iofdm.hpp
│   ├── rx/ ichannel_estimator.hpp iequalizer.hpp inoise_estimator.hpp
│   └── sim/ link_simulator.hpp metrics.hpp
├── scripts/check_all.sh
├── src/
│   ├── channel/pdp.cpp
│   ├── core/config.cpp workspace.cpp
│   ├── dsp/pocketfft_engine.cpp
│   ├── phy/frame_layout.cpp
│   ├── sim/link_simulator.cpp
│   └── main.cpp
└── tests/
    ├── data/bad_cp_etu.json describe_default.txt describe_demo.txt
    │        not_json.json unknown_key.json
    ├── test_config.cpp test_fft.cpp test_frame_layout.cpp
    └── test_interfaces.cpp test_pdp.cpp test_rng.cpp test_workspace.cpp
```

## Files

- `.clang-format` — Google-based formatting configuration for project sources.
- `.github/workflows/ci.yml` — CI matrix building and testing GCC and Clang presets.
- `.gitignore` — Excludes build outputs, results and editor state.
- `CMakeLists.txt` — Root CMake build, warning flags, libraries and test registration.
- `CMakePresets.json` — Configure, build and test presets for GCC and Clang.
- `README.md` — Project overview, status, build commands, CLI usage and layout.
- `THIRD_PARTY.md` — Dependency pins, licences, usage and SHA256 hashes.
- `cmake/Dependencies.cmake` — Pinned FetchContent declarations with URL hashes.
- `cmake/RunAndCheck.cmake` — Generic test helper checking exit code and output.
- `configs/default.json` — Default EPA profile configuration.
- `configs/demo.json` — Demo EXP profile configuration.
- `docs/PHASE1_CLOSEOUT_REPORT.md` — Closeout tasks T1–T8 changes, verification results and tag details.
- `docs/PHASE1_DOCUMENTATION.md` — Consolidated Phase 1 implementation and verification record.
- `docs/PHASE2_PLAN.md` — Superseded draft Phase 2 implementation plan.
- `docs/PROJECT_FILES.md` — This one-line-per-file repository inventory.
- `docs/assumptions.md` — Normative assumptions, conventions and change log baseline.
- `include/ofdm/channel/ichannel.hpp` — Frozen TDL channel interface declaration.
- `include/ofdm/channel/pdp.hpp` — Power-delay profile types and utility declarations.
- `include/ofdm/core/config.hpp` — Configuration schema, validation and derived-quantity declarations.
- `include/ofdm/core/conventions.hpp` — Shared normative constants and conversion helpers.
- `include/ofdm/core/rng.hpp` — Deterministic RNG and complex AWGN helper.
- `include/ofdm/core/types.hpp` — Shared scalar, vector, bit and modulation types.
- `include/ofdm/core/workspace.hpp` — Pre-allocated simulation workspace buffer declarations.
- `include/ofdm/dsp/ifft_engine.hpp` — Frozen unitary FFT engine interface.
- `include/ofdm/dsp/pocketfft_engine.hpp` — PocketFFT engine factory declaration.
- `include/ofdm/link/feedback_channel.hpp` — Delayed modulation-decision feedback queue implementation.
- `include/ofdm/link/icqi_estimator.hpp` — Frozen CQI estimator interface.
- `include/ofdm/link/ilink_adaptation_policy.hpp` — Frozen link-adaptation policy interface.
- `include/ofdm/phy/frame_layout.hpp` — Frame layout, pilot positions and PN9 declarations.
- `include/ofdm/phy/imodulator.hpp` — Frozen QAM modulator interface.
- `include/ofdm/phy/iofdm.hpp` — Frozen OFDM modulator and demodulator interfaces.
- `include/ofdm/rx/ichannel_estimator.hpp` — Frozen channel estimator interface.
- `include/ofdm/rx/iequalizer.hpp` — Frozen equalizer interface.
- `include/ofdm/rx/inoise_estimator.hpp` — Frozen noise-variance estimator interface.
- `include/ofdm/sim/link_simulator.hpp` — Simulator stages, results and runPoint declaration.
- `include/ofdm/sim/metrics.hpp` — Frame result and link-level metric aggregation.
- `scripts/check_all.sh` — Configures, builds and tests every preset.
- `src/channel/pdp.cpp` — 3GPP PDP sampling, exponential PDP and Bessel J0.
- `src/core/config.cpp` — JSON parsing, validation rules and derived quantities.
- `src/core/workspace.cpp` — Workspace buffer allocation from frame layout.
- `src/dsp/pocketfft_engine.cpp` — Unitary PocketFFT engine implementation and factory.
- `src/phy/frame_layout.cpp` — Subcarrier mapping, pilot generation and PN9 sequence.
- `src/sim/link_simulator.cpp` — LinkSimulator dependency-injection constructor only.
- `src/main.cpp` — `ofdm_sim` command-line interface.
- `tests/data/bad_cp_etu.json` — Negative fixture rejected by cyclic-prefix rule.
- `tests/data/describe_default.txt` — Exact golden `--describe` output for default profile.
- `tests/data/describe_demo.txt` — Exact golden `--describe` output for demo profile.
- `tests/data/not_json.json` — Negative fixture containing malformed JSON.
- `tests/data/unknown_key.json` — Negative fixture containing an unknown configuration key.
- `tests/test_config.cpp` — Configuration loading, validation and derivation tests.
- `tests/test_fft.cpp` — Unitary FFT, Parseval and convolution tests.
- `tests/test_frame_layout.cpp` — Frame layout and pilot-sequence tests.
- `tests/test_interfaces.cpp` — Interface stubs, feedback, metrics and construction tests.
- `tests/test_pdp.cpp` — Power-delay profile and Bessel correlation tests.
- `tests/test_rng.cpp` — RNG determinism, independence and noise statistics tests.
- `tests/test_workspace.cpp` — Workspace sizing and pointer-stability tests.
