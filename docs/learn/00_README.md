# Study Guide to the Phase 1 Codebase (`ofdm-amc`)

This guide explains the `ofdm-amc` repository at tag **`v0.1-plan`** (the end of Phase 1: Design Freeze). It assumes that you know **basic C++ only** — variables, `if`/`for`, functions, simple classes, `std::vector`, and `#include` — and that you have a telecom background but want the mathematics re-derived and connected to the code.

> Every code excerpt is copied from a real file and cited as `path:line-line`. Every command shown was actually run in this repository and its output is real (shortened with `...` where necessary). All numbers (η, `T_frame`, PDP powers, ρ, PN9 bits, etc.) come from running the program/tests or from a script whose result is checked against the tests. Where a reason is inferred rather than documented, it is labelled **likely**.

## How to use this guide

1. Start with `01_big_picture.md` for the map of the transmit → channel → receive chain.
2. Read `02_math.md`; each derivation ends with a **"→ in the code"** pointer to exact functions and lines.
3. Read `03_cpp_from_this_repo.md` if modern C++ is new to you; each concept has a real excerpt and a standalone example in `examples/`.
4. Read `04_code_walkthrough.md` for a file-by-file walk through every header and source in dependency order.
5. Read `05_cmake_and_build.md` and `06_compilers_and_tools.md` for CMake, Ninja, compilers, warnings, and sanitizers.
6. Read `07_tests.md` for GoogleTest/CTest and an analysis of all 77 tests.
7. Keep `08_commands_cheatsheet.md` open while working; use `09_glossary.md` as a reference and `10_exercises.md` for practice.

## Suggested reading order

| Step | Chapter | Why first? |
|---|---|---|
| 1 | `01_big_picture.md` | Without the TX → Channel → RX map, code details are meaningless |
| 2 | `02_math.md` (sections 1–4) | The unitary DFT, OFDM symbol, and CP underpin everything else |
| 3 | `02_math.md` (sections 5–13) | Grid, PN9, overhead, SNR, PDP, Doppler, validation rules |
| 4 | `03_cpp_from_this_repo.md` | Learn the modern C++ actually used here (with compiled examples) |
| 5 | `04_code_walkthrough.md` | Read the files one by one, linked back to math and C++ |
| 6 | `05_cmake_and_build.md` → `06_compilers_and_tools.md` | Build system, presets, warnings, sanitizers |
| 7 | `07_tests.md` | What every test protects and why its tolerance is what it is |
| 8 | `08_commands_cheatsheet.md` and `10_exercises.md` | Hands-on practice |

## One-page map of the repository

```text
ofdm-amc/
├── CMakeLists.txt            CMake targets: ofdm_core, ofdm_sim, unit_tests, CLI tests
├── CMakePresets.json         5 presets: debug, release, asan, clang-release, clang-asan
├── cmake/
│   ├── Dependencies.cmake    4 FetchContent dependencies with SHA256 hashes
│   └── RunAndCheck.cmake     Run the CLI and check exit/stdout/stderr/golden output
├── scripts/check_all.sh      Configure, build, and test all 5 presets with -Werror
├── configs/                  default.json and demo.json
├── include/ofdm/
│   ├── core/                 types, conventions, rng, config, workspace
│   ├── dsp/                  ifft_engine (interface), pocketfft_engine (factory)
│   ├── phy/                  frame_layout, imodulator*, iofdm*
│   ├── channel/              pdp, ichannel*
│   ├── rx/                   ichannel_estimator*, iequalizer*, inoise_estimator*
│   ├── link/                 feedback_channel, icqi_estimator*, ilink_adaptation_policy*
│   └── sim/                  metrics, link_simulator (DI constructor implemented)
├── src/
│   ├── core/config.cpp       JSON parsing, V1–V14, derive()
│   ├── core/workspace.cpp    Pre-allocated buffers
│   ├── dsp/pocketfft_engine.cpp
│   ├── phy/frame_layout.cpp  Grid layout + PN9 + pilots
│   ├── channel/pdp.cpp       EPA/EVA/ETU/EXP + J0
│   ├── sim/link_simulator.cpp Dependency-injection constructor
│   └── main.cpp              CLI: --describe / --validate-only
├── tests/                    7 GoogleTest files + 5 golden/fixture files
├── docs/                     Phase 1 documentation, assumptions, closeout report, this guide
└── .github/workflows/ci.yml  Matrix: release / asan / clang-release
```

Entries marked `*` are **declared only**: the interface exists, but its implementation belongs to Phase 2/3.

## Coverage table: file → chapter that explains it

### Build and tool files

| File | Primary chapters |
|---|---|
| `CMakeLists.txt` | `05` (top to bottom), `04` (targets) |
| `CMakePresets.json` | `05` |
| `cmake/Dependencies.cmake` | `05` |
| `cmake/RunAndCheck.cmake` | `05`, `07` |
| `scripts/check_all.sh` | `05`, `08` |
| `.github/workflows/ci.yml` | `06` |
| `.clang-format` | `06` |
| `.gitignore` | `05` |
| `configs/default.json` | `04`, `02` |
| `configs/demo.json` | `04`, `02` |

### Headers under `include/` (20 files)

| File | Chapters |
|---|---|
| `include/ofdm/core/types.hpp` | `04`, `03`, `02` |
| `include/ofdm/core/conventions.hpp` | `04`, `02` |
| `include/ofdm/core/rng.hpp` | `04`, `02`, `03` |
| `include/ofdm/core/config.hpp` | `04`, `02` |
| `include/ofdm/core/workspace.hpp` | `04`, `03` |
| `include/ofdm/dsp/ifft_engine.hpp` | `04`, `03` |
| `include/ofdm/dsp/pocketfft_engine.hpp` | `04`, `02` |
| `include/ofdm/phy/frame_layout.hpp` | `04`, `02` |
| `include/ofdm/phy/imodulator.hpp` | `04` (declared only) |
| `include/ofdm/phy/iofdm.hpp` | `04` (declared only) |
| `include/ofdm/channel/pdp.hpp` | `04`, `02` |
| `include/ofdm/channel/ichannel.hpp` | `04` (declared only) |
| `include/ofdm/rx/ichannel_estimator.hpp` | `04` (declared only) |
| `include/ofdm/rx/iequalizer.hpp` | `04` (declared only) |
| `include/ofdm/rx/inoise_estimator.hpp` | `04` (declared only) |
| `include/ofdm/link/feedback_channel.hpp` | `04`, `03` |
| `include/ofdm/link/icqi_estimator.hpp` | `04` (declared only) |
| `include/ofdm/link/ilink_adaptation_policy.hpp` | `04` (declared only) |
| `include/ofdm/sim/metrics.hpp` | `04`, `07` |
| `include/ofdm/sim/link_simulator.hpp` | `04`, `03` |

### Sources under `src/` (7 files)

| File | Chapters |
|---|---|
| `src/core/config.cpp` | `04` (structure then function-by-function), `02`, `03`, `07` |
| `src/core/workspace.cpp` | `04`, `03` |
| `src/dsp/pocketfft_engine.cpp` | `04`, `02`, `07` |
| `src/phy/frame_layout.cpp` | `04`, `02`, `07` |
| `src/channel/pdp.cpp` | `04`, `02`, `07` |
| `src/sim/link_simulator.cpp` | `04`, `03`, `07` |
| `src/main.cpp` | `04` (structure then `main`), `07` (CLI tests) |

### Tests (7 code files + 5 data files)

| File | Chapters |
|---|---|
| `tests/test_fft.cpp` | `07`, `04`, `02` |
| `tests/test_config.cpp` | `07`, `04`, `02` |
| `tests/test_rng.cpp` | `07`, `04`, `02` |
| `tests/test_frame_layout.cpp` | `07`, `04`, `02` |
| `tests/test_pdp.cpp` | `07`, `04`, `02` |
| `tests/test_workspace.cpp` | `07`, `04` |
| `tests/test_interfaces.cpp` | `07`, `04`, `03` |
| `tests/data/bad_cp_etu.json` | `07` |
| `tests/data/unknown_key.json` | `07` |
| `tests/data/not_json.json` | `07` |
| `tests/data/describe_default.txt` | `07`, `04` (`main.cpp`) |
| `tests/data/describe_demo.txt` | `07`, `04` (`main.cpp`) |

### Documentation

| File | Role |
|---|---|
| `README.md` | Project introduction and status; summarised in `01` |
| `THIRD_PARTY.md` | Dependencies, licences, SHA256; covered in `05` |
| `docs/assumptions.md` | Conventions C1–C10 and assumptions A-01…A-13; used in `02` |
| `docs/archive/phase1/PHASE1_DOCUMENTATION.md` | Full Phase 1 document and errata E1–E7 |
| `docs/archive/phase1/PHASE1_CLOSEOUT_REPORT.md` | Closeout report T1–T8 |
| `docs/archive/phase2/PHASE2_PLAN.md` | **SUPERSEDED DRAFT** — not implemented in Phase 1 |
| `docs/archive/phase1/PROJECT_FILES.md` | Repository file inventory |

## Compiled examples (`docs/learn/examples/`)

Each example is a single `.cpp` file of at most 60 lines whose first line is the exact compile/run command. Every example compiled warning-free and its real output is pasted into the chapter that uses it.

```sh
g++ -std=c++20 -Wall -Wextra -Wconversion -Wsign-conversion \
    -Iinclude -Ibuild/release/_deps/nlohmann_json-src/include \
    docs/learn/examples/exNN.cpp build/release/libofdm_core.a -o /tmp/exNN
```

| Example | What it shows | Chapters |
|---|---|---|
| `ex01_complex.cpp` | `std::complex`, `abs`/`norm`/`conj`/`exp` | `02`, `03` |
| `ex02_span.cpp` | `std::span` over `vector` and `array` | `03` |
| `ex03_unique_ptr.cpp` | Abstract interface, `override`/`final`, `unique_ptr`, RAII | `03` |
| `ex04_fft8.cpp` | Unitary FFT with `makeFftEngine(8)` on a delta and round trip | `02`, `04` |
| `ex05_bins.cpp` | Active/pilot/null bins of the default grid | `02`, `04` |
| `ex06_pdp.cpp` | EPA PDP and ρ for 5/70/300 Hz | `02`, `04` |
| `ex07_pn9.cpp` | PN9 sequence and first 8 pilots | `02`, `04` |
| `ex08_derived.cpp` | `derive()` output for the default profile | `02`, `04` |
| `ex09_rng.cpp` | Two independent RNG streams from the same seed | `02`, `04` |
| `ex10_json.cpp` | Parsing and accessing nlohmann/json | `03` |
| `ex11_config_error.cpp` | `[V10]` error and `allow_isi` escape hatch | `04`, `07` |
| `ex12_lambda.cpp` | Lambda, `sort`, `for_each` | `03` |
| `ex13_string_view.cpp` | `std::string_view` | `03` |
| `ex14_enum.cpp` | `enum class`, `constexpr`, `noexcept`, `static_cast` | `03` |
| `ex15_workspace.cpp` | `Workspace`, `std::span`, move, pointer stability | `03`, `04` |
| `ex16_load_config.cpp` | `loadConfig`, `ConfigPtr`, `std::filesystem::path` | `03`, `04` |
| `ex17_cli11.cpp` | CLI11 option/flag parsing | `03` |
| `ex18_map.cpp` | `std::map` merging of delays and `std::lround` | `03` |

## Build state underlying this guide

- Tools: GCC 13.3.0, Clang 18.1.3, CMake 3.28.3, Ninja 1.12.1, Ubuntu 24.04.5.
- The release and ASan presets were configured, built, and tested in this workspace: **77/77 tests passed** in both.
- All examples were compiled with exactly the commands at the top of each file and produced the outputs shown in the chapters.
- To use Clang in this environment, prepend the local install to `PATH`: `PATH="$HOME/.local/bin:$PATH"` (local Clang 18 under `~/.local/llvm-18`).
