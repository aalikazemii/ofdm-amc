# 08 — Command Cheat Sheet

Every command in this chapter was actually run in this workspace; the output shown is the real output (long lines shortened with `...`). Run all commands from the repository root, `/home/ali/fara/ofdm-amc`.

## 8.1 Toolchain check

| Command | What it tells you | Real output (first line) |
|---|---|---|
| `g++ --version \| head -1` | GCC version | `g++ (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0` |
| `clang++ --version \| head -1` | Clang version (found via `~/.local/bin` here) | `Ubuntu clang version 18.1.3 (1ubuntu1)` |
| `cmake --version \| head -1` | CMake version (≥ 3.25 required) | `cmake version 3.28.3` |
| `ninja --version` | Ninja version | `1.12.1` |
| `which clang++` | Is Clang on `PATH`? (here: no output, `~/.local/bin` not on default `PATH`) | — |
| `PATH="$HOME/.local/bin:$PATH" which clang++` | With local bin appended | `/home/ali/.local/bin/clang++` |
| `clang-format --version` | Formatter availability | exit 127: `/bin/sh: 1: clang-format: not found` |

## 8.2 Configure, build, and test

| Command | One-line explanation | Expected result |
|---|---|---|
| `cmake --preset release` | Configure Release + Ninja into `build/release` (first time also fetches pinned dependencies) | `-- Configuring done`, `-- Generating done`, build files written to `build/release`; rc 0 |
| `cmake --preset debug` | Configure Debug + Ninja into `build/debug` | rc 0; first run in this workspace took 26.9 s (dependency download) |
| `cmake --preset asan` | Configure Debug + ASan/UBSan into `build/asan` | rc 0; re-run here: `Configuring done (0.2s)` |
| `cmake --preset release -DOFDM_WARNINGS_AS_ERRORS=ON` | Same but `-Werror` is on (what CI and `check_all.sh` pass) | rc 0; `-Werror` then appears in every compile command |
| `cmake --build --preset release` | Incremental build of `libofdm_core.a`, `ofdm_sim`, `unit_tests` | from clean: `[25/25] Linking CXX executable unit_tests`; when up to date: `ninja: no work to do.` |
| `cmake --build --preset debug` | Build all debug targets | 25 steps, ending `[25/25] Linking CXX executable unit_tests` |
| `cmake --build --preset asan` | Build sanitizer-instrumented targets | `ninja: no work to do.` when up to date; rc 0 |
| `cmake --build --preset release --target clean` | Delete generated build outputs | `[1/1] Cleaning all built files...` / `Cleaning... 26 files.` |
| `ctest --preset release` | Run all 77 CTest tests with Release artifacts | `100% tests passed, 0 tests failed out of 77` |
| `ctest --preset asan` | Run all 77 tests under ASan + UBSan | `100% tests passed, 0 tests failed out of 77` (about 2.27 s) |
| `ctest --preset release --output-on-failure` | Same, showing captured output only for failures | identical summary when all pass; shown in real output below |

Real output of a full Release run (tail):

```text
$ ctest --preset release --output-on-failure | tail -8
Start 76: cli_usage_exclusive
76/77 Test #76: cli_usage_exclusive ... Passed    0.01 sec
      Start 77: cli_help
77/77 Test #77: cli_help ... Passed    0.01 sec

100% tests passed, 0 tests failed out of 77

Total Test time (real) =   0.23 sec
```

Real output of the ASan preset run (tail, after the `asan` preset was configured, built, and tested in this workspace):

```text
$ ctest --preset asan --output-on-failure | tail -4

100% tests passed, 0 tests failed out of 77

Total Test time (real) =   2.27 sec
```

Real re-configure (dependencies already fetched) and asan configure:

```text
$ cmake --preset release
Preset CMake variables:

  CMAKE_BUILD_TYPE="Release"

-- Using the multi-header code from /home/ali/fara/ofdm-amc/build/release/_deps/nlohmann_json-src/include/
-- Configuring done (0.3s)
-- Generating done (0.0s)
-- Build files have been written to: /home/ali/fara/ofdm-amc/build/release

$ cmake --preset asan 2>&1 | tail -8

  CMAKE_BUILD_TYPE="Debug"
  OFDM_ENABLE_SANITIZERS="ON"

-- Using the multi-header code from /home/ali/fara/ofdm-amc/build/asan/_deps/nlohmann_json-src/include/
-- Configuring done (0.2s)
-- Generating done (0.0s)
-- Build files have been written to: /home/ali/fara/ofdm-amc/build/asan
```

Real clean and rebuild of Release:

```text
$ cmake --build --preset release --target clean
[1/1] Cleaning all built files...
Cleaning... 26 files.

$ cmake --build --preset release
[1/25] Building CXX object CMakeFiles/ofdm_core.dir/src/channel/pdp.cpp.o
...
[25/25] Linking CXX executable unit_tests
```

> On a fresh checkout, delete nothing by hand: `cmake --preset release && cmake --build --preset release && ctest --preset release` recreates everything under `build/release/` from the CMake files. `build/` is git-ignored.

## 8.3 Listing and filtering tests

| Command | One-line explanation | Real expected output |
|---|---|---|
| `ctest --preset release -N` | List registered tests without running | 77 lines of test names, ending `Total Tests: 77` |
| `ctest --preset release -N \| tail -2` | Just the count | `Total Tests: 77` |
| `ctest --preset release -R '^Fft\\.'` | Run only tests whose name matches the regex `^Fft\.` | `100% tests passed, 0 tests failed out of 6` |
| `ctest --preset release -R 'Pn9'` | Run both PN9 tests | `100% tests passed, 0 tests failed out of 2` |
| `ctest --preset release -R 'Rules/ConfigReject'` | Run the 15 parameterised rule-rejection tests | `100% tests passed, 0 tests failed out of 15` |
| `ctest --preset release -R 'RoundTrip'` | Substring filter also matches FFT round trips and the modulation-index test | `100% tests passed, 0 tests failed out of 6` (4 FFT sizes + `Config.RoundTrip` + `Interfaces.ModulationIndexRoundTrip`) |
| `ctest --preset release -R '^Config\\.'` | Only tests whose names start with `Config.` | `100% tests passed, 0 tests failed out of 10` (the 10 regular `Config.*` tests; the 15 parameterised `Rules/ConfigReject.*` tests are not matched) |
| `./build/release/unit_tests --gtest_list_tests` | Ask GoogleTest directly for its test list | suites `Fft.`, `Config.`, ... with indented test names |
| `./build/release/unit_tests --gtest_filter='Fft.Delta*'` | Run matching GoogleTest cases directly | `[  PASSED  ] 1 test.` |
| `./build/release/unit_tests --gtest_brief=1` | Run all 66 GoogleTest cases with brief output | `[==========] 66 tests from 12 test suites ran. (17 ms total)` / `[  PASSED  ] 66 tests.` |

Real outputs:

```text
$ ctest --preset release -N | tail -5
Test #75: cli_usage_missing_file
  Test #76: cli_usage_exclusive
  Test #77: cli_help

Total Tests: 77

$ ctest --preset release -R '^Fft\.'
Test project /home/ali/fara/ofdm-amc/build/release
    Start 1: Fft.ForwardMatchesDefinition
1/6 Test #1: Fft.ForwardMatchesDefinition .....   Passed    0.00 sec
    ...
6/6 Test #6: Fft.BadArguments .................   Passed    0.00 sec

100% tests passed, 0 tests failed out of 6

$ ctest --preset release -R 'Pn9'
Test project /home/ali/fara/ofdm-amc/build/release
    Start 25: Pn9.GoldenSequence
1/2 Test #25: Pn9.GoldenSequence ...............   Passed    0.00 sec
    Start 26: Pn9.PeriodAndWeight
2/2 Test #26: Pn9.PeriodAndWeight ..............   Passed    0.00 sec

100% tests passed, 0 tests failed out of 2

$ ./build/release/unit_tests --gtest_filter='Fft.Delta*'
Running main() from /home/ali/fara/ofdm-amc/build/release/_deps/googletest-src/googletest/src/gtest_main.cc
Note: Google Test filter = Fft.Delta*
[==========] Running 1 test from 1 test suite.
[----------] 1 test from Fft
[ RUN      ] Fft.DeltaTransformsToConstant
[       OK ] Fft.DeltaTransformsToConstant (0 ms)
[----------] 1 test from Fft (0 ms total)
[==========] 1 test from 1 test suite ran. (0 ms total)
[  PASSED  ] 1 test.

$ ./build/release/unit_tests --gtest_brief=1 2>&1 | tail -6
Running main() from /home/ali/fara/ofdm-amc/build/release/_deps/googletest-src/googletest/src/gtest_main.cc
[==========] 66 tests from 12 test suites ran. (17 ms total)
[  PASSED  ] 66 tests.
```

`-R` is CTest's regex filter on test names. CTest names use dots and slashes (`Rules/ConfigReject.ThrowsWithRuleId/V10_etu_cp`), so anchor with `^...$` when you need an exact test; inside a single-quoted shell string `\\.` passes a literal backslash-dot to the regex engine.

## 8.4 Running the CLI (`ofdm_sim`)

| Command | What it does | Exit code |
|---|---|---|
| `./build/release/ofdm_sim --config configs/default.json --validate-only` | Parse JSON, apply V1–V14, print `OK: <profile>` | 0 |
| `./build/release/ofdm_sim --config configs/default.json --describe` | Print the full derived table exactly as `tests/data/describe_default.txt` | 0 |
| `./build/release/ofdm_sim --config configs/default.json` | Print the derived table and the Phase-2 note `(simulation engine: Phase 2, WBS 2.7)` | 0 |
| `./build/release/ofdm_sim --help` | Print help (handled as a normal exit, not an error) | 0 |
| `./build/release/ofdm_sim` | Missing required option | 2 |
| `./build/release/ofdm_sim --config does/not/exist.json` | CLI11 `ExistingFile` check fails before `main` runs | 2 |
| `./build/release/ofdm_sim --config configs/default.json --describe --validate-only` | Mutually exclusive flags | 2 |
| `./build/release/ofdm_sim --config tests/data/bad_cp_etu.json --validate-only` | Configuration rejected by V10 | 1 |
| `./build/release/ofdm_sim --config tests/data/unknown_key.json --validate-only` | Unknown JSON key rejected | 1 |
| `./build/release/ofdm_sim --config tests/data/not_json.json --validate-only` | Malformed JSON rejected | 1 |

Real outputs:

```text
$ ./build/release/ofdm_sim --config configs/default.json --validate-only
OK: default
(exit 0)

$ ./build/release/ofdm_sim --config configs/default.json --describe
profile            default
N / K / N_CP / D_f 256 / 200 / 18 / 8
F_s                3.840 MHz   T_s 260.42 ns
T_u / T_CP / T_sym 66.67 / 4.69 / 71.35 us
T_frame            0.9990 ms (14 symbols)
pilots / data / null per symbol  25 / 175 / 56   data RE per frame 2450
efficiency eta     0.8175
channel            tdl EPA, L-1 = 2 samples, rho = 0.9523
mod        bits/frm     pkts      pad      peak Mb/s    peak SE
QPSK           4900        4      740          4.100      1.367
16-QAM         9800        9      440          9.226      3.075
64-QAM        14700       14      140         14.351      4.784
(exit 0)

$ ./build/release/ofdm_sim --config configs/demo.json --describe
profile            demo
N / K / N_CP / D_f 64 / 52 / 16 / 4
F_s                0.960 MHz   T_s 1041.67 ns
T_u / T_CP / T_sym 66.67 / 16.67 / 83.33 us
T_frame            1.1667 ms (14 symbols)
pilots / data / null per symbol  13 / 39 / 12   data RE per frame 546
efficiency eta     0.6000
channel            tdl EXP, L-1 = 4 samples, rho = 0.9353
mod        bits/frm     pkts      pad      peak Mb/s    peak SE
QPSK           1092        1       52          0.878      1.125
16-QAM         2184        2      104          1.755      2.251
64-QAM         3276        3      156          2.633      3.376
(exit 0)

$ ./build/release/ofdm_sim --config configs/default.json --describe | tail -1
64-QAM        14700       14      140         14.351      4.784
$ ./build/release/ofdm_sim --config configs/default.json | tail -1
(simulation engine: Phase 2, WBS 2.7)
(exit 0)

$ ./build/release/ofdm_sim
usage error: --config is required
(exit 2)

$ ./build/release/ofdm_sim --config does/not/exist.json
usage error: --config: File does not exist: does/not/exist.json
(exit 2)

$ ./build/release/ofdm_sim --config configs/default.json --describe --validate-only
usage error: --describe excludes --validate-only
(exit 2)

$ ./build/release/ofdm_sim --config tests/data/bad_cp_etu.json --validate-only
configuration error: [V10] cyclic prefix too short: N_CP = 18 < L - 1 = 19
(exit 1)

$ ./build/release/ofdm_sim --config tests/data/unknown_key.json --validate-only
configuration error: unknown key 'ofdm.n_cp_len'
(exit 1)

$ ./build/release/ofdm_sim --config tests/data/not_json.json --validate-only
configuration error: failed to parse config file 'tests/data/not_json.json': [json.exception.parse_error.101] parse error at line 2, column 1: syntax error while parsing value - unexpected end of input; expected '[', '{', or a literal
(exit 1)

$ ./build/release/ofdm_sim --help
OFDM adaptive-modulation link-level simulator
Usage: ./build/release/ofdm_sim [OPTIONS]

Options:
  -h,--help                   Print this help message and exit
  --config TEXT:FILE REQUIRED Configuration file (JSON)
  --describe Excludes: --validate-only
                              Print the derived configuration
  --validate-only Excludes: --describe
                              Validate the configuration only
(exit 0)
```

To see the exit code yourself in bash, run the command and then `echo $?` (or `cmd; echo "rc=$?"`). The `(exit N)` labels above record the exit codes observed when each command was run.

## 8.5 Compiling and running an example or your own program

All 18 examples have their exact command on the first line. Library-linking examples use:

```sh
g++ -std=c++20 -Wall -Wextra -Wconversion -Wsign-conversion \
    -Iinclude -Ibuild/release/_deps/nlohmann_json-src/include \
    docs/learn/examples/exNN_name.cpp build/release/libofdm_core.a -o /tmp/exNN_name && /tmp/exNN_name
```

Real run:

```text
$ g++ -std=c++20 -Wall -Wextra -Wconversion -Wsign-conversion -Iinclude -Ibuild/release/_deps/nlohmann_json-src/include docs/learn/examples/ex04_fft8.cpp build/release/libofdm_core.a -o /tmp/ex04_fft8 && /tmp/ex04_fft8
X[0] = (0.353553,0.000000)
...
X[7] = (0.353553,0.000000)
1/sqrt(8) = 0.353553
round-trip max error = 0.000000
```

Pure-C++ examples (no project headers) need only:

```sh
g++ -std=c++20 -Wall -Wextra -Wconversion -Wsign-conversion \
    docs/learn/examples/ex01_complex.cpp -o /tmp/ex01_complex && /tmp/ex01_complex
```

- `-Iinclude` finds `ofdm/...` project headers.
- `-Ibuild/release/_deps/nlohmann_json-src/include` finds `<nlohmann/json_fwd.hpp>` included by `config.hpp`; without it the compile fails with "No such file or directory".
- `build/release/libofdm_core.a` supplies the compiled functions (FFT, PDP, config, layout, ...), so `build/release` must have been built first.
- The CLI11 example additionally uses `-Ibuild/release/_deps/cli11-src/include` and no library (CLI11 is header-only).
- The plain-C++ `ex10_json.cpp` includes nlohmann/json's full header from the `_deps` include directory (header-only).

To compile with Clang instead, replace `g++` by `clang++` (after `export PATH="$HOME/.local/bin:$PATH"`). To reproduce the extra conversion diagnostics discussed in `06`, add `-Wconversion` alone, then add `-Wsign-conversion`.

## 8.6 Git commands for orientation

| Command | One-line explanation | Real output |
|---|---|---|
| `git log --oneline --decorate -5` | Recent history; shows where `HEAD` and the tag are | `6e61f18 (HEAD -> main) docs: Phase 1 closeout report and inventory entry`; `fbb221f (tag: v0.1-plan) docs: assumptions, README, THIRD_PARTY; ci: GitHub Actions`; then `9cfbe8b`, `35737d6`, `3a64aa8` |
| `git tag -n` | List tags and annotation | `v0.1-plan       M1 Design Freeze: DP1 (PocketFFT, JSON config) and DP2 (frozen interfaces) passed` |
| `git describe --tags --exact-match HEAD` | Check whether `HEAD` itself carries the tag | fails (rc 128): `fatal: no tag exactly matches '6e61f182...'` — `v0.1-plan` is on the earlier commit `fbb221f` |
| `git status --porcelain` | Machine-readable working-tree status | `?? docs/learn/` (this guide is the only untracked path; tracked files untouched) |
| `git ls-files` | Every tracked file (use for the coverage checklist) | 56 tracked paths (see `00_README.md` tables) |

Real outputs:

```text
$ git log --oneline --decorate -5
6e61f18 (HEAD -> main) docs: Phase 1 closeout report and inventory entry
fbb221f (tag: v0.1-plan) docs: assumptions, README, THIRD_PARTY; ci: GitHub Actions
9cfbe8b test: unit and CLI tests for Phase 1
35737d6 feat(cli): ofdm_sim --describe/--validate-only
3a64aa8 feat: frozen interfaces, Workspace, LinkSimulator DI constructor

$ git tag -n
v0.1-plan       M1 Design Freeze: DP1 (PocketFFT, JSON config) and DP2 (frozen interfaces) passed

$ git describe --tags --exact-match HEAD
fatal: no tag exactly matches '6e61f18214426db2e3f4a18c7fbd8bb2dd7114c2'

$ git status --porcelain
?? docs/learn/
```

## 8.7 Inspecting build artifacts

| Command | One-line explanation | Real output |
|---|---|---|
| `file build/release/libofdm_core.a build/release/ofdm_sim build/release/unit_tests` | Show artifact types | `libofdm_core.a: current ar archive`; `ofdm_sim: ELF 64-bit LSB pie executable, x86-64, ...`; `unit_tests: ELF 64-bit LSB pie executable, x86-64, ...` |
| `ar t build/release/libofdm_core.a` | List the archive's object files | `config.cpp.o`, `workspace.cpp.o`, `pocketfft_engine.cpp.o`, `frame_layout.cpp.o`, `pdp.cpp.o`, `link_simulator.cpp.o` (one per `ofdm_core` source) |
| `grep -m1 '"command"' build/release/compile_commands.json \| cut -c1-420` | Show the first compiler command (one JSON entry per compile; the file has 18 `"command"` entries here) | starts `"command": "/usr/bin/c++ -DPOCKETFFT_NO_MULTITHREADING -I.../include -I.../nlohmann_json-src/include -isystem .../pocketfft-src -O3 -DNDEBUG -std=c++20 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Wnon-virtual-dtor -Werror -o ..."` (debug tree has `-g` in place of `-O3 -DNDEBUG`) |
| `ls build/release` | Top level of a configured preset | `CMakeCache.txt CMakeFiles CTestTestfile.cmake Testing _deps bin build.ninja cmake_install.cmake compile_commands.json lib libofdm_core.a ofdm_sim unit_tests unit_tests[1]_include.cmake unit_tests[1]_tests.cmake` |

## 8.8 Typical workflows in order

1. **First clone: configure, build, test Release.**
   ```sh
   cmake --preset release -DOFDM_WARNINGS_AS_ERRORS=ON
   cmake --build --preset release
   ctest --preset release --output-on-failure
   ```
2. **Inner loop after editing one source.** Rebuild only changed files with `cmake --build --preset release` (Ninja re-runs only affected steps), then a filtered test such as `ctest --preset release -R '^Config\\.'` or `./build/release/unit_tests --gtest_filter='Config.Derived*'`.
3. **Debug build with symbols.** `cmake --preset debug && cmake --build --preset debug`; use `build/debug/unit_tests` (compiled with `-g`).
4. **Memory/UB checks.** `cmake --preset asan && cmake --build --preset asan && ctest --preset asan --output-on-failure`. To make UBSan errors fail a run immediately, prefix with `UBSAN_OPTIONS=halt_on_error=1` (see `06`).
5. **Clang (where installed).** Prepend the local bin directory on the command line, e.g. `PATH="$HOME/.local/bin:$PATH" cmake --preset clang-release -DOFDM_WARNINGS_AS_ERRORS=ON` (the `which` check in 8.1 confirms `clang++` lives there in this workspace), then build and test the `clang-release` preset. In this workspace that preset was not built, so no Clang build output is claimed.
6. **All presets at once (what the repo script does).** `bash scripts/check_all.sh` loops over `debug release asan clang-release` with `-DOFDM_WARNINGS_AS_ERRORS=ON`, then tries `clang-asan` with SKIPPED fallback and prints `ALL GREEN`. This guide did not run the whole script; Release and ASan were run individually (source: `scripts/check_all.sh:1-19`).
7. **Inspect the CLI before Phase 2 exists.** `./build/release/ofdm_sim --config configs/default.json --describe` shows every derived quantity and the three modulation rows; without `--describe` it adds `(simulation engine: Phase 2, WBS 2.7)`.
8. **See a [Vn] rule fire.** `./build/release/ofdm_sim --config tests/data/bad_cp_etu.json --validate-only` exits 1 with `configuration error: [V10] ...`.
