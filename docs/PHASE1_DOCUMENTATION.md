# OFDM-AMC Simulator — Phase 1 Documentation

**Project:** OFDM-based wireless link-level simulator with adaptive modulation
(`ofdm_core` library + `ofdm_sim` CLI)
**Phase:** Phase 1 (Days 1–5), WBS 1.3–1.4, gates DP1 (FFT library + config format) and
DP2 (Design Freeze)
**Normative reference:** `OFDM-AMC-SPEC-001` and `PHASE1_IMPLEMENTATION_BRIEF.md`

---

## 1. Status

**Phase 1 complete and verified.** All Phase 1 files have been created:

- the repository layout matches brief section 1 (plus `cmake/RunAndCheck.cmake` as the CLI test
  helper and `docs/PHASE2_PLAN.md`, a superseded draft);
- all 20 frozen public headers exist with the specified signatures;
- Phase 1 components are implemented: PocketFFT unitary FFT, deterministic RNG, `SimConfig`
  loading/validation/derived quantities, `FrameLayout` with PN9 pilots, 3GPP PDP tables and
  portable J0, `Workspace`, `FeedbackChannel`, `LinkMetrics`, the `LinkSimulator`
  dependency-injection constructor, and the `ofdm_sim` CLI;
- Phase 2/3 algorithms are declared as interfaces only; `LinkSimulator::runPoint` is declared
  and intentionally not defined;
- unit tests (66 discovered GoogleTest cases), 11 CLI tests, configs, test fixtures, CI
  workflow, and supporting docs are in place.

Verification executed on the local WSL toolchain (Ubuntu 24.04.5 LTS, GCC 13.3.0,
Clang 18.1.3, CMake 3.28.3, Ninja 1.12.1), every preset configured with
`-DOFDM_WARNINGS_AS_ERRORS=ON`:

| Preset | Configure/build | Warnings | Tests |
|---|---|---|---|
| `debug` (GCC) | clean | 0 | 77/77 passed |
| `release` (GCC) | clean | 0 | 77/77 passed |
| `asan` (GCC, ASan + UBSan) | clean | 0 | 77/77 passed, no sanitizer findings |
| `clang-release` (Clang 18.1.3) | clean | 0 | 77/77 passed |
| `clang-asan` (Clang 18.1.3, ASan + UBSan) | clean | 0 | 77/77 passed, no sanitizer findings |

`scripts/check_all.sh` completes with `ALL GREEN`; the `--describe` output for
`configs/default.json` matches brief section 9.3 exactly and the `--describe` output for
`configs/demo.json` matches the demo golden values; both are locked by exact golden-file tests.
CI runs `gcc-release` (`release`), `gcc-asan` (`asan`) and `clang-release` (`clang-release`)
presets on Ubuntu 24.04 with `-DOFDM_WARNINGS_AS_ERRORS=ON`.

---

## 2. Repository layout

```text
ofdm-amc/
├── CMakeLists.txt
├── CMakePresets.json
├── cmake/
│   ├── Dependencies.cmake
│   └── RunAndCheck.cmake
├── .clang-format
├── .gitignore
├── .github/workflows/ci.yml
├── README.md
├── THIRD_PARTY.md
├── configs/
│   ├── default.json
│   └── demo.json
├── docs/
│   ├── assumptions.md
│   ├── PROJECT_FILES.md
│   ├── PHASE1_DOCUMENTATION.md
│   └── PHASE2_PLAN.md
├── include/ofdm/
│   ├── core/      types.hpp conventions.hpp rng.hpp config.hpp workspace.hpp
│   ├── dsp/       ifft_engine.hpp pocketfft_engine.hpp
│   ├── phy/       frame_layout.hpp imodulator.hpp iofdm.hpp
│   ├── channel/   ichannel.hpp pdp.hpp
│   ├── rx/        ichannel_estimator.hpp inoise_estimator.hpp iequalizer.hpp
│   ├── link/      icqi_estimator.hpp ilink_adaptation_policy.hpp feedback_channel.hpp
│   └── sim/       metrics.hpp link_simulator.hpp
├── src/
│   ├── core/      config.cpp workspace.cpp
│   ├── dsp/       pocketfft_engine.cpp
│   ├── phy/       frame_layout.cpp
│   ├── channel/   pdp.cpp
│   ├── sim/       link_simulator.cpp
│   └── main.cpp
├── tests/
│   ├── test_fft.cpp test_config.cpp test_rng.cpp test_frame_layout.cpp
│   ├── test_pdp.cpp test_workspace.cpp test_interfaces.cpp
│   └── data/
│       ├── bad_cp_etu.json
│       ├── unknown_key.json
│       ├── not_json.json
│       ├── describe_default.txt
│       └── describe_demo.txt
└── scripts/
    └── check_all.sh
```

---

## 3. Build system, toolchain and CI

### 3.1 `CMakeLists.txt`

- CMake minimum 3.25; project `ofdm_amc` (C++20).
- `CMAKE_CXX_STANDARD 20`, `CMAKE_CXX_STANDARD_REQUIRED ON`, `CMAKE_CXX_EXTENSIONS OFF`,
  `CMAKE_EXPORT_COMPILE_COMMANDS ON`.
- Options:
  - `OFDM_WARNINGS_AS_ERRORS` (default `OFF`): adds `-Werror`.
  - `OFDM_ENABLE_SANITIZERS` (default `OFF`): adds
    `-fsanitize=address,undefined -fno-omit-frame-pointer` to compile and link options.
  - `OFDM_BUILD_TESTS` (default `ON`).
- `ofdm_warnings` `INTERFACE` target (applied to project targets only):
  `-Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Wnon-virtual-dtor`; with
  `OFDM_WARNINGS_AS_ERRORS=ON` adds `-Werror`.
- `ofdm_core` static library: `src/core/config.cpp`, `src/core/workspace.cpp`,
  `src/dsp/pocketfft_engine.cpp`, `src/phy/frame_layout.cpp`, `src/channel/pdp.cpp`,
  `src/sim/link_simulator.cpp`. Links `nlohmann_json::nlohmann_json` PUBLIC, `pocketfft` and
  `ofdm_warnings` PRIVATE. Public include dir `include/`.
- `ofdm_sim` executable: `src/main.cpp`, links `ofdm_core`, `CLI11::CLI11`, `ofdm_warnings`.
- `unit_tests`: all seven `tests/*.cpp` files, links `GTest::gtest_main`, `ofdm_core`,
  `ofdm_warnings`; compile definition `OFDM_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"`;
  `gtest_discover_tests(unit_tests)`.
- Registered CLI tests (11), all executed through `cmake/RunAndCheck.cmake`; each test checks the
  exact exit code and, where listed, stdout/stderr regex or exact golden stdout file. No
  `WILL_FAIL` or `PASS_REGULAR_EXPRESSION` properties are used (those ignore exit codes or
  invert regex results):

| Test name | Args | Exit | Output check |
|---|---|---|---|
| `cli_describe_default` | `--config configs/default.json --describe` | 0 | `STDOUT_FILE tests/data/describe_default.txt` (exact) |
| `cli_describe_demo` | `--config configs/demo.json --describe` | 0 | `STDOUT_FILE tests/data/describe_demo.txt` (exact) |
| `cli_validate_default` | `--config configs/default.json --validate-only` | 0 | `STDOUT_REGEX "^OK: default"` |
| `cli_validate_demo` | `--config configs/demo.json --validate-only` | 0 | `STDOUT_REGEX "^OK: demo"` |
| `cli_reject_bad_cp` | `--config tests/data/bad_cp_etu.json --validate-only` | 1 | `STDERR_REGEX "configuration error: \\[V10\\]"` |
| `cli_reject_unknown_key` | `--config tests/data/unknown_key.json --validate-only` | 1 | `STDERR_REGEX "unknown key 'ofdm\\.n_cp_len'"` |
| `cli_reject_not_json` | `--config tests/data/not_json.json --validate-only` | 1 | `STDERR_REGEX "configuration error"` |
| `cli_usage_no_args` | *(none)* | 2 | `STDERR_REGEX "--config"` |
| `cli_usage_missing_file` | `--config does/not/exist.json` | 2 | exit code only |
| `cli_usage_exclusive` | `--config configs/default.json --describe --validate-only` | 2 | exit code only |
| `cli_help` | `--help` | 0 | `STDOUT_REGEX "--config"` |

  A crash produces a non-numeric `RESULT_VARIABLE` (e.g. `Segmentation fault`), which never
  equals the expected integer exit code, so crashes always fail.
  `tests/data/describe_default.txt` is copied verbatim from brief §9.3 (12 lines, trailing
  newline); `tests/data/describe_demo.txt` was generated once from `ofdm_sim --describe` and every
  number was checked against the closeout T2.4 table (all match).

### 3.2 `CMakePresets.json`

Version 6, Ninja generator, `binaryDir = ${sourceDir}/build/${presetName}`.

| Preset | Type | Cache variables |
|---|---|---|
| `debug` | configure/build/test | `CMAKE_BUILD_TYPE=Debug` |
| `release` | configure/build/test | `CMAKE_BUILD_TYPE=Release` |
| `asan` | configure/build/test | `CMAKE_BUILD_TYPE=Debug`, `OFDM_ENABLE_SANITIZERS=ON` |
| `clang-release` | configure/build/test | inherits `release`, `CMAKE_CXX_COMPILER=clang++` |
| `clang-asan` | configure/build/test | inherits `asan`, `CMAKE_CXX_COMPILER=clang++` |

All test presets set `output.outputOnFailure = true`; each clang preset uses
`binaryDir = ${sourceDir}/build/${presetName}` so builds do not collide.

### 3.3 `cmake/Dependencies.cmake`

| Package | Pin | Licence | Notes |
|---|---|---|---|
| nlohmann/json | tag `v3.11.3` | MIT | `JSON_BuildTests OFF`; fetched via GitHub archive tarball URL |
| PocketFFT | commit `2b80f5e8f323e5c5f5aa8f4f579265d9c364728d` | BSD-3-Clause | `INTERFACE` target, `SYSTEM` include dir, `POCKETFFT_NO_MULTITHREADING`; tarball URL |
| CLI11 | tag `v2.4.2` | BSD-3-Clause | linked only by `ofdm_sim`; tarball URL |
| GoogleTest | tag `v1.15.2` | BSD-3-Clause | only when `OFDM_BUILD_TESTS`, `INSTALL_GTEST OFF`; tarball URL |

Tags/commit pins are identical to the brief; archive URLs are used instead of git clones because
the WSL network throttled/clogged full git clones during verification while still being
reproducible (fixed tag/commit tarballs). Every download is pinned with `URL_HASH SHA256=...`
(hashes recorded in `THIRD_PARTY.md`).

### 3.4 CI, formatting, ignore, scripts

- `.github/workflows/ci.yml`: on push and pull request, matrix `{ gcc-release, gcc-asan,
  clang-release }` on `ubuntu-24.04`; installs `ninja-build`, `g++`, `clang`; configures the
  matching preset (`release`, `asan`, `clang-release`) with `-DOFDM_WARNINGS_AS_ERRORS=ON`;
  builds; runs `ctest --preset <preset>`.
- `.clang-format`: `BasedOnStyle: Google`, `IndentWidth: 4`, `ColumnLimit: 120`,
  `AccessModifierOffset: -4`.
- `.gitignore`: `build/`, `results/`, `compile_commands.json`, `.vscode/`, `.idea/`,
  `__pycache__/`.
- `scripts/check_all.sh`: `set -euo pipefail`; for each mandatory preset in
  `debug release asan clang-release`: `cmake --preset`, `cmake --build --preset`, `ctest --preset`
  with `-DOFDM_WARNINGS_AS_ERRORS=ON`; then tries `clang-asan`, printing
  `clang-asan: SKIPPED (<reason>)` if its configure or build/link fails; then prints
  `ALL GREEN`.

---

## 4. Conventions and frozen decisions

| ID | Convention |
|---|---|
| C1 | Zero-based indices; frame grids row-major `[symbol][fft_bin]` |
| C2 | Unitary DFT in both directions, scale `1/sqrt(N)`; Parseval holds |
| C3 | SNR = Es/N0 per data subcarrier; `sigma^2 = 10^(-SNR_dB/10)` per sample/subcarrier |
| C4 | All constellations and pilot sequence have unit average energy |
| C5 | `w ~ CN(0, sigma^2)`: real and imaginary parts i.i.d. `N(0, sigma^2/2)` |
| C6 | Bits MSB-first, one per `uint8_t` (0/1) |
| C7 | CRC-16/CCITT-FALSE: poly `0x1021`, init `0xFFFF`, no reflection, xorout 0, check `0x29B1` |
| C8 | SI units; dB = `10 log10` of power ratios |
| C9 | Round half away from zero (`std::lround`) |
| C10 | One independent RNG stream per (base seed, SNR-point index) via `std::seed_seq` |

### Default PHY / frame layout

- N = 256, Δf = 15 kHz, F_s = 3.84 MHz, N_CP = 18, 14 symbols/frame, D_f = 8.
- K = 200 active subcarriers: logical indices `-100..-1, +1..+100` (DC excluded); FFT bins
  `b_a = l_a mod N` (non-negative).
- Pilots at active positions `a mod 8 == 0` (25 positions); data at remaining 175 positions;
  null bins: 56 bins (DC + 55 guard), ascending.
- Data RE order: `n = m*|D| + i`; pilots occupy the same bins in every symbol.
- PN9: `s[i+9] = s[i+5] XOR s[i]`, seed `s[0..8] = 1`, output `pn[n] = s[n+9]`; period 511,
  256 ones.
- Pilot `c_j = ((1 - 2 pn[2j]) + j (1 - 2 pn[2j+1])) / sqrt(2)` (unit-energy QPSK).
- Overhead: `eta = (175/200) * (256/274) = 0.8175`.
- Packets: 1024 payload + 16 CRC = 1040 bits; packets/frame 4 / 9 / 14.

### Link adaptation defaults

`target_per = 0.10` (1040-bit packets, evaluated on EPA), `margin_db = 2.0`,
`hysteresis_db = 1.0`, `feedback_delay_frames = 1`.

### Power-delay profiles (`[CH-1]`, `[CH-2]`)

- 3GPP tables: EPA (7 taps), EVA (9 taps), ETU (9 taps).
- Conversion: `d = lround(tau * F_s)`; merge co-located taps by summing linear powers;
  normalise so `sum P = 1`.
- `EXP`: `P_l ∝ exp(-l / decaySamples)` for `l = 0..expTaps-1`, normalised.
- Inter-frame correlation `rho = J0(2*pi*f_D*T_frame)` with
  `T_frame = N_sym*(N + N_CP)/F_s`.

---

## 5. Configuration schema and validation

### 5.1 `configs/default.json`

```json
{
  "profile": "default",
  "seed": 20261215,
  "ofdm": {
    "n_fft": 256, "n_active_subcarriers": 200, "n_cp": 18, "n_symbols_per_frame": 14,
    "pilot_spacing": 8, "subcarrier_spacing_hz": 15000.0
  },
  "packet": { "payload_bits_per_packet": 1024, "crc": "crc16_ccitt" },
  "channel": { "type": "tdl", "pdp": "EPA", "exp_taps": 5, "exp_decay_samples": 1.0,
               "doppler_hz": 70.0, "rho": -1.0, "allow_isi": false },
  "receiver": { "estimator": "ls_linear", "equalizer": "zf", "noise_variance": "null_bins", "zf_floor": 1e-12 },
  "link_adaptation": { "policy": "threshold", "fixed_modulation": 4, "target_per": 0.10,
                       "margin_db": 2.0, "hysteresis_db": 1.0, "feedback_delay_frames": 1 },
  "sweep": { "snr_db": [0.0, 36.0, 1.0], "min_packet_errors": 100, "min_frames": 200, "max_frames": 200000 },
  "output": { "dir": "results/default" }
}
```

### 5.2 `configs/demo.json` differences

- `profile: "demo"`, `seed: 7`.
- `ofdm`: `n_fft 64`, `n_active_subcarriers 52`, `n_cp 16`, `pilot_spacing 4`.
- `channel`: `pdp "EXP"`, `exp_taps 5`, `exp_decay_samples 1.5`.
- `sweep`: `snr_db [0, 30, 3]`, `min_packet_errors 50`, `min_frames 100`, `max_frames 5000`.
- `output.dir`: `results/demo`.

### 5.3 Parsing rules

- Every key optional; missing keys use struct defaults.
- Unknown keys at any level are errors: `unknown key '<section>.<key>'` (root keys use the bare
  key).
- `rho < 0` derives from Doppler; `0 <= rho <= 1` overrides.
- `fixed_modulation` ∈ {4, 16, 64}.
- `crc` must equal `"crc16_ccitt"` when present.
- JSON parse errors, type errors and missing files are wrapped in `ofdm::ConfigError`.
- `toJson` round-trips exactly through `configFromJson`.

### 5.4 Validation rules (V1–V14)

| Rule | Constraint |
|---|---|
| V1 | `n_fft >= 16` |
| V2 | `n_active_subcarriers` even and `2 <= K <= n_fft - 2` |
| V3 | `0 <= n_cp <= n_fft` |
| V4 | `n_symbols_per_frame >= 1` |
| V5 | `pilot_spacing >= 1` and `ceil(K / D_f) >= 2` |
| V6 | `subcarrier_spacing_hz > 0` |
| V7 | `payload_bits_per_packet > 0` and multiple of 8 |
| V8 | `2 * N_sym * |D| >= payload + 16` |
| V9 | `channel.type ∈ {awgn, tdl}`; `pdp ∈ {EPA, EVA, ETU, EXP}`; `exp_taps >= 1`; `exp_decay_samples > 0`; `doppler_hz >= 0`; `rho <= 1` |
| V10 | `n_cp >= d_max` unless `allow_isi` is true |
| V11 | if `estimator != perfect`: `D_f * (d_max + 1) <= n_fft` |
| V12 | `estimator ∈ {perfect, ls_linear, lmmse}`; `equalizer ∈ {zf, mmse, mmse_unbiased}`; `noise_variance ∈ {genie, null_bins}`; `zf_floor > 0` |
| V13 | `policy ∈ {fixed, threshold}`; `0 < target_per < 1`; `hysteresis_db >= 0`; `margin_db` finite; `0 <= feedback_delay_frames <= 10` |
| V14 | `snr_db` exactly 3 elements `[start, stop, step]`, `step > 0`, `stop >= start`; `min_packet_errors >= 1`; `min_frames >= 1`; `max_frames >= min_frames` |

Every failure message starts with `[Vn]` (e.g.
`[V10] cyclic prefix too short: N_CP = 18 < L - 1 = 19`).

`snrPoints()` returns `start + i*step` for `i = 0 .. floor((stop-start)/step + 1e-9)`.

### 5.5 Derived quantities (`derive()`)

- `F_s = N*Δf`, `T_s = 1/F_s`, `T_u = N*T_s`, `T_cp = N_cp*T_s`,
  `T_sym = (N+N_cp)*T_s`, `T_frame = N_sym*T_sym`, occupied bandwidth `K*Δf`.
- `n_pilot = ceil(K/D_f)`, `n_data = K - n_pilot`, `n_null = N - K`,
  `data_re = N_sym * n_data`.
- `η = (n_data/K) * N/(N + N_cp)`. `rho` per section 3; `d_max` per section 3.
- Per modulation M ∈ {4, 16, 64}: `bits = data_re * log2(M)`,
  `packets = floor(bits / 1040)`, `padding = bits - 1040*packets`,
  `peak_goodput = packets*1024 / T_frame`, `peak_SE = peak_goodput / (K*Δf)`.

### 5.6 Golden values

**Default (`F_s = 3.84 MHz`):**

| Quantity | Value |
|---|---|
| T_s | 260.4167 ns |
| T_u / T_cp / T_sym | 66.6667 / 4.6875 / 71.3542 µs |
| T_frame | 0.998958… ms (= 14·274/3.84e6 s) |
| n_pilot / n_data / n_null / data_re | 25 / 175 / 56 / 2450 |
| η | 0.8175182481751825 |
| d_max (EPA) | 2 |
| ρ (70 Hz) | 0.9523187909404301 |
| bits/frame (QPSK/16/64) | 4900 / 9800 / 14700 |
| packets/frame | 4 / 9 / 14 |
| padding bits | 740 / 440 / 140 |
| peak goodput | 4.100 / 9.226 / 14.351 Mb/s |
| peak SE | 1.367 / 3.075 / 4.784 b/s/Hz |

**Demo (`F_s = 0.96 MHz`):**

- T_frame = 1.16667 ms; 13 pilots / 39 data / 12 null / 546 data RE; η = 0.6;
- d_max (EXP 5 taps) = 4; ρ (70 Hz) = 0.9352505570608636;
- packets/frame 1 / 2 / 3; padding 52 / 104 / 156;
- peak goodput 0.878 / 1.755 / 2.633 Mb/s;
- peak SE 1.125 / 2.251 / 3.376 b/s/Hz.

**PDPs at 3.84 MHz:**

```text
EPA delays 0 1 2
    powers 0.9912052364639174 0.006122287926592284 0.0026724756094903507
EVA delays 0 1 3 4 7 10
    powers 0.4119574763568824 0.4900991241668845 0.029674151410333225
           0.04812583838783615 0.015218726361072807 0.004924683316990884
ETU delays 0 1 2 6 9 19
    powers 0.37234566903718186 0.3125036164816059 0.15625180824080295
           0.07831141152146706 0.04941116025608047 0.0311763344628618
EXP(5 taps, decay 1.5) delays 0 1 2 3 4
    powers 0.5045833852976505 0.25906174799123205 0.13300673630520576
           0.06828793536574641 0.03506019504016537
```

**`besselJ0` reference values:**

- `J0(0) = 1`
- `J0(2.404825557695773) ≈ 0` (`|value| < 1e-13`)
- `J0(1) = 0.7651976865579666`
- `J0(10) = -0.2459357644513483`

**Doppler correlation at T_frame = 14·274/3.84e6:**

- 5 Hz → 0.9997537888205759
- 70 Hz → 0.9523187909404301
- 300 Hz → 0.2917059672777706

**Frame layout golden values (default):**

- `activeBins[0..2] = 156, 157, 158`
- `activeBins[98..101] = 254, 255, 1, 2`
- `activeBins[197..199] = 98, 99, 100`
- `logicalIndex[0] = -100`, `[99] = -1`, `[100] = +1`, `[199] = +100`
- `pilotPositions = 0, 8, 16, …, 192` (25 entries)
- `dataPositions[0..8] = 1, 2, 3, 4, 5, 6, 7, 9, 10`
- `nullBins` begins `0, 101, 102` and ends `153, 154, 155` (56 entries)
- `pn9(64) = 0000111101110000101100110110111101000011100110000100100010101110`
  (period 511, first 511 bits contain 256 ones)
- First 8 pilots × √2: `(1,1) (1,1) (-1,-1) (-1,-1) (1,-1) (-1,-1) (1,1) (1,1)`;
  every pilot has `|c|² = 1` within 1e-15.

---

## 6. Public headers (`include/ofdm/`)

Every header is self-contained, has `#pragma once`, and starts with a one-line purpose/spec
comment. Signatures match brief section 5 exactly.

### 6.1 `core/types.hpp`

- Aliases: `cf64 = std::complex<double>`, `CVec = std::vector<cf64>`,
  `RVec = std::vector<double>`, `Bits = std::vector<std::uint8_t>`.
- `enum class Modulation : int { QPSK = 4, QAM16 = 16, QAM64 = 64 }`, `kNumModulations = 3`.
- `order(m)` returns the constellation size; `bitsPerSymbol(m)` returns 2/4/6;
  `modulationIndex(m)` returns 0/1/2; `modulationFromIndex(i)` maps back; `toString(m)` returns
  `"QPSK"`, `"16-QAM"`, `"64-QAM"`.
- `ConfigError : std::runtime_error`.

### 6.2 `core/conventions.hpp`

Namespace `ofdm::conv`:

- `kCrcBits = 16`, `kCrcPoly = 0x1021`, `kCrcInit = 0xFFFF`, `kCrcCheck = 0x29B1`.
- `noiseVarianceFromSnrDb(snrDb) = 10^(-snrDb/10)`.
- `dbToLin(db) = 10^(db/10)`, `linToDb(x) = 10*log10(x)`.
- `unitaryScale(n) = 1/sqrt(n)`.
- `qamEnergy(M) = 2(M-1)/3`.
- `roundHalfAway(x) = std::lround(x)`.

### 6.3 `core/rng.hpp`

Header-only implementation of `Rng`:

- Constructor seeds `std::mt19937_64` with `std::seed_seq` over four 32-bit words:
  `baseSeed` low/high, `streamId` low/high (no `base + index` collisions).
- `bits(span<uint8_t>)`: uniform 0/1 from `eng_() & 1u`.
- `normal()`: `N(0,1)` from `std::normal_distribution<double>`.
- `addCawgn(span<cf64>, variance)`: adds `CN(0, variance)` with component std
  `sqrt(variance/2)`; real and imaginary draws are taken into named variables in a fixed order
  so GCC and Clang produce identical streams.
- `engine()` exposes the underlying `std::mt19937_64`.

### 6.4 `core/config.hpp`

Structs with defaults:

- `OfdmParams`: `nFft=256`, `nActiveSubcarriers=200`, `nCp=18`, `nSymbolsPerFrame=14`,
  `pilotSpacing=8`, `subcarrierSpacingHz=15000.0`.
- `PacketParams`: `payloadBitsPerPacket=1024`, `kCrcBits=16`, `packetBits()`.
- `ChannelParams`: `type="tdl"`, `pdp="EPA"`, `expTaps=5`, `expDecaySamples=1.0`,
  `dopplerHz=70.0`, `rho=-1.0`, `allowIsi=false`.
- `ReceiverParams`: `estimator="ls_linear"`, `equalizer="zf"`, `noiseVariance="null_bins"`,
  `zfFloor=1e-12`.
- `LinkAdaptationParams`: `policy="threshold"`, `fixedModulation=QPSK`, `targetPer=0.10`,
  `marginDb=2.0`, `hysteresisDb=1.0`, `feedbackDelayFrames=1`.
- `SweepParams`: `snrDb{0.0, 36.0, 1.0}`, `minPacketErrors=100`, `minFrames=200`,
  `maxFrames=200000`.
- `SimConfig`: profile `"default"`, seed `20261215`, all sub-structs, `outputDir="results/default"`.
- `ConfigPtr = std::shared_ptr<const SimConfig>` (immutability by type).

API: `loadConfig(file)`, `configFromJson(json)`, `toJson(c)`, `validate(c)`, `snrPoints(c)`,
`maxDelaySamples(ch, fsHz)`, `Derived` (timing fields, counts, `efficiency`, `rho`,
`channelMaxDelay`, `perMod` vector of `PerMod{m, bitsPerFrame, packetsPerFrame, paddingBits,
peakGoodputBps, peakSe}`), `derive(c)`.

### 6.5 `core/workspace.hpp`

`Workspace(const FrameLayout&)`: non-copyable, movable. Spans:
`txBits` and `rxBits` (`dataRePerFrame * 6`), `dataSymbols` (`dataRePerFrame`),
`txGrid`/`rxGrid` (`nSym * nFft`), `txTime`/`rxTime` (`samplesPerFrame`),
`channelEstimate` (`nSym * nActive`), `equalized` (`dataRePerFrame`),
`postSnr` (`dataRePerFrame`), `fftScratch` (`nFft`).

### 6.6 `dsp/ifft_engine.hpp`

`IFftEngine`: virtual destructor, `size()`, `forward(in, out)`, `inverse(in, out)` — unitary in
both directions; size mismatches throw `std::invalid_argument`; in-place allowed.

### 6.7 `dsp/pocketfft_engine.hpp`

`std::unique_ptr<IFftEngine> makeFftEngine(std::size_t n, std::string_view backend = "pocketfft")`;
throws `ConfigError` if `n < 2` or the backend is unknown.

### 6.8 `phy/frame_layout.hpp`

`FrameLayout(const OfdmParams&)` with accessors for FFT size, active count, symbol count, CP
length, `logicalIndex`, `activeBins`, `pilotPositions`, `dataPositions`, `nullBins`,
`pilotSymbols`, data RE counts per symbol/frame, samples per symbol/frame.
Free functions: `Bits pn9(int nBits)`, `CVec pilotSequence(int nPilots)`.

### 6.9 Phase 2/3 interface headers

- `phy/imodulator.hpp`: `IModulator` — `modulation()`, `bitsPerSymbol()`, `map`, `demapHard`.
- `phy/iofdm.hpp`: `IOfdmModulator` (`buildGrid`, `modulate`) and `IOfdmDemodulator`
  (`demodulate`).
- `channel/ichannel.hpp`: `IChannel` (`advanceFrame(Rng&)`, `apply`, `frequencyResponse`,
  `maxDelay`).
- `channel/pdp.hpp`: implemented PDP API (`PowerDelayProfile` with `delays`, `powers`,
  `maxDelay()`; `samplePdp3gpp`, `exponentialPdp`, `besselJ0`, `rhoFromDoppler`).
- `rx/ichannel_estimator.hpp`: `IChannelEstimator::estimate(rxGrid, hEst)`.
- `rx/inoise_estimator.hpp`: `INoiseVarianceEstimator::estimate(rxGrid)`.
- `rx/iequalizer.hpp`: `IEqualizer::equalize(Y, H, noiseVar, xHat, postSnr)`.
- `link/icqi_estimator.hpp`: `ICqiEstimator::effectiveSnrDb(postSnr, m)`.
- `link/ilink_adaptation_policy.hpp`: `ILinkAdaptationPolicy` (`reset`, `select(postSnr)`).
- `link/feedback_channel.hpp`: implemented inline `FeedbackChannel(int delayFrames)`:
  queue pre-filled with `delayFrames` QPSK entries; `pushAndPop(decision)` returns the delayed
  decision; delay 0 passes decisions straight through.
- `sim/metrics.hpp`: `FrameResult` and header-only `LinkMetrics` with `add`, `ber`, `per`,
  `goodputBps(tFrameS)`, `spectralEfficiency(tFrameS, occupiedBwHz)`.
- `sim/link_simulator.hpp`: `Stages` (3 modulators indexed by `modulationIndex()`, `ofdmTx`,
  `ofdmRx`, `channel`, `estimator`, `noiseEstimator`, `equalizer`, `cqi`, `policy`),
  `PointResult` (SNR, `LinkMetrics`, per-modulation usage array), `LinkSimulator(ConfigPtr,
  Stages)` with `runPoint(snrDb, pointIndex)` declared only, `config()` accessor.

---

## 7. Source implementations (`src/`)

### 7.1 `src/core/config.cpp`

- Helpers: `checkKeys` (unknown key errors), `readOpt<T>` (optional typed reads),
  `sectionPtr` (section type check), `dataPositionsCount`, `parseFixedModulation`.
- `loadConfig`: opens file (`ConfigError` if missing), parses JSON wrapping
  `json::parse_error`/`json::exception` in `ConfigError`, calls `configFromJson`.
- `configFromJson`: validates root object, checks/reads every section key with defaults,
  calls `validate`, returns `std::make_shared<const SimConfig>`.
- `toJson`: emits the full schema including `crc: "crc16_ccitt"` and integer
  `fixed_modulation`.
- `validate`: V1–V14 in order with `[Vn]`-prefixed messages (see section 5.4).
- `snrPoints`: inclusive arithmetic progression with `1e-9` tolerance on the count.
- `maxDelaySamples`: 0 for `awgn`; EXP uses `exponentialPdp`; EPA/EVA/ETU use
  `samplePdp3gpp` at `F_s = N*Δf`; unknown enums throw `[V9]`.
- `derive`: computes all timing, count, efficiency, rho, max-delay and per-modulation
  quantities.

### 7.2 `src/core/workspace.cpp`

Sizes every buffer once in the constructor using `size_t` arithmetic: bit buffers `6*dataRe`,
data/equalized/post-SNR `dataRe`, grids `nSym*nFft`, time signals `samplesPerFrame`, channel
estimate `nSym*nActive`, FFT scratch `nFft`.

### 7.3 `src/dsp/pocketfft_engine.cpp`

`PocketFftEngine` wraps `pocketfft::c2c`:
- shape `{n}`, stride `sizeof(cf64)` bytes (in/out), axis `{0}`, scale `1/sqrt(n)` in both
  directions;
- span size check throws `std::invalid_argument("FFT size mismatch")`;
- `makeFftEngine(n, backend)`: `n < 2` → `ConfigError("[DP1] FFT size must be >= 2")`;
  backend `"pocketfft"` constructs the engine; anything else →
  `ConfigError("[DP1] unknown FFT back end '...'")`.

### 7.4 `src/phy/frame_layout.cpp`

- Logical indices: `l = -K/2 .. K/2`, skip 0; bin `((l % N) + N) % N`.
- Pilots at `a = 0, D_f, 2D_f, ... < K`; data at remaining active positions ascending.
- Null bins: all bins not active ascending (includes DC).
- `pn9`: `s = {1,...,1}` (9 entries); push `s[i+5] ^ s[i]` with `i = s.size()-9` until
  `s.size() >= nBits+9`; output `s[9..9+nBits)`.
- `pilotSequence`: `c = pn9(2n)`;
  `c_j = ((1 - 2*c[2j]) + i*(1 - 2*c[2j+1])) / sqrt(2)`.

### 7.5 `src/channel/pdp.cpp`

- Static EPA/EVA/ETU tables with delays (ns) and relative powers (dB).
- `samplePdp3gpp`: `std::map<int,double> merged`, delay `lround(tau*1e-9*fsHz)`, linear power
  `10^(dB/10)` summed for co-located taps, normalised to unit sum, outputs ascending delays
  and powers.
- `exponentialPdp`: `exp(-l/decaySamples)` normalised; delays `0..nTaps-1`.
- `besselJ0`: midpoint rule with `n = 32 + ceil(|x|)` points over `[0, pi]`.
- `rhoFromDoppler`: `besselJ0(2*pi*f_D*tFrameS)`.

### 7.6 `src/sim/link_simulator.cpp`

Constructor only: throws
`std::invalid_argument("LinkSimulator: missing stage '...'")` if `cfg` is null or any stage
pointer is null (checks the three modulators with names `modulator[0..2]`, then `ofdmTx`,
`ofdmRx`, `channel`, `estimator`, `noiseEstimator`, `equalizer`, `cqi`, `policy`).
`runPoint` is intentionally not defined.

### 7.7 `src/main.cpp`

- CLI11 application with `--config` (required, `CLI::ExistingFile`), `--describe` and
  `--validate-only` (mutually exclusive via `excludes`).
- Exit codes: 0 success/help, 2 usage/parse errors, 1 `ConfigError` printed as
  `configuration error: <what>` on stderr.
- `--validate-only` prints `OK: <profile>`.
- `--describe` prints the exact derived report from brief section 9.3; with neither flag it
  prints the same report plus `(simulation engine: Phase 2, WBS 2.7)`.

### 7.8 Expected `--describe` output (default config)

```text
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
```

### 7.9 Expected `--validate-only` output

```text
OK: default
```

---

## 8. Tests (`tests/`)

Tolerances are fixed as specified in the brief; no tolerance is relaxed.

### 8.1 `test_fft.cpp` (DP1)

| Test | Assertion |
|---|---|
| Round trip, N ∈ {64, 100, 256, 1024} | `max |IFFT(FFT(x)) - x| < 1e-12` for `x ~ CN(0,1)` |
| Parseval, same sizes | relative error `<= 1e-12` |
| Matches definition, N ∈ {64, 256} | 8 k values vs O(N²) reference `< 1e-10` |
| Inverse definition, N = 64 | 8 k values vs `e^{+j…}` reference `< 1e-10` |
| In-place | `forward(x,x)` bit-identical to `forward(x,y)` |
| Circular convolution, N = 256 | `|Y[k] - H[k]*X[k]| < 1e-12` with plain DFT `H` of `h={1, 0.5j, -0.25+0.1j}` |
| Delta | `forward(delta)` = `1/sqrt(N)` on every bin within `1e-15` |
| Bad arguments | `makeFftEngine(1)`, unknown backend throw `ConfigError`; span mismatch throws `std::invalid_argument` |

### 8.2 `test_config.cpp` (DP2)

- Shipped `default.json` and `demo.json` load without throwing.
- Immutability `static_assert` on `loadConfig` return type.
- `toJson(*configFromJson(toJson(*cfg))) == toJson(*cfg)` for both profiles.
- Derived values for default and demo match section 5.6 to `1e-12` relative.
- `snrPoints` on `[0, 30, 3]` → 11 points, last 30.0.
- Parameterised rejection cases:
  - `n_fft 8` → V1
  - `n_active_subcarriers 201` → V2; `256` → V2
  - `n_cp -1` → V3
  - `n_symbols_per_frame 0` → V4
  - `pilot_spacing 200` → V5
  - `subcarrier_spacing_hz 0` → V6
  - `payload_bits_per_packet 1001` → V7; `8000` → V8
  - `pdp "XYZ"` → V9
  - `pdp "ETU"` → V10
  - `pdp "EVA"` + `pilot_spacing 32` → V11
  - `equalizer "magic"` → V12
  - `target_per 1.5` → V13
  - `snr_db [10, 0, 1]` → V14
  - Each message contains the `[Vn]` tag.
- `ofdm.n_cp_len` unknown key → message contains `unknown key 'ofdm.n_cp_len'`.
- `"n_fft": "256"` type error → `ConfigError`.
- Missing file, `not_json.json`, `unknown_key.json` → `ConfigError`.
- `pdp "ETU"` + `allow_isi true` validates.

### 8.3 `test_rng.cpp`

- Complex noise: 4e5 samples, variance 0.25 — `E|w|²` within 1 %, each component 0.125 within
  1.5 %, `|E[w²]| < 0.0025`.
- Determinism: same (seed, stream) yields identical bits.
- Stream independence: streams 3 and 4 differ.
- No collision: `Rng(1,1)` vs `Rng(2,0)` differ in first 256 bits.

### 8.4 `test_frame_layout.cpp`

- Default counts: 25 pilots, 175 data, 56 null, 2450 data RE, 3836 samples/frame.
- Active∪null = all bins (disjoint, complete); pilot∪data = all active positions; DC never
  active.
- Golden bins, logical indices, pilot positions, first data positions, null bin boundaries.
- PN9 golden 64-bit string; 511-bit period contains 256 ones.
- First 8 pilots × √2 golden values; all pilots unit energy within `1e-15`.
- Demo: 13 pilots, 39 data, 12 null.

### 8.5 `test_pdp.cpp`

- Golden delays/powers for EPA, EVA, ETU at 3.84 MHz and EXP(5, 1.5) to `1e-14`;
  `ΣP = 1` within `1e-14`.
- `besselJ0` reference values to `1e-13`.
- `rhoFromDoppler` values for 5/70/300 Hz to `1e-12`.

### 8.6 `test_workspace.cpp`

- Default layout sizes: `txBits = 14700`, `rxBits = 14700`, `dataSymbols = 2450`,
  `txGrid = 3584`, `txTime = 3836`, `rxTime = 3836`, `rxGrid = 3584`,
  `channelEstimate = 2800`, `equalized = 2450`, `postSnr = 2450`, `fftScratch = 256`.
- All span `data()` pointers unchanged on a second call.

### 8.7 `test_interfaces.cpp`

- Includes all 20 headers under `include/ofdm/`.
- Defines minimal stubs of all ten interfaces (including `IFftEngine`) and builds `Stages`;
  `LinkSimulator` construction succeeds with the default config.
- Null config and every single null stage (each of the three modulators and each other stage)
  throw `std::invalid_argument`.
- `FeedbackChannel(2)`: push QAM64, QAM16, QPSK, QPSK → pop QPSK, QPSK, QAM64, QAM16;
  `FeedbackChannel(0)` passes through.
- `LinkMetrics`: two identical frames (`bits 4160`, `bitErrors 4`, `packets 4`,
  `packetErrors 1`, `goodPayloadBits 3072`) → `per = 0.25`, `ber = 8/8320`,
  `goodputBps(1e-3) = 3.072e6`.
- `modulationIndex`/`modulationFromIndex` round trip for all three modulations.

### 8.8 CLI tests (registered via `ofdm_cli_test` and `RunAndCheck.cmake`)

All 11 tests listed in §3.1 assert the exact exit code in addition to their output check:

- `cli_describe_default`, `cli_describe_demo` — exit 0 and exact golden stdout file comparison.
- `cli_validate_default`, `cli_validate_demo` — exit 0 and `^OK: <profile>` on stdout.
- `cli_reject_bad_cp` — exit 1 and `configuration error: [V10]` on stderr.
- `cli_reject_unknown_key` — exit 1 and `unknown key 'ofdm.n_cp_len'` on stderr.
- `cli_reject_not_json` — exit 1 and `configuration error` on stderr.
- `cli_usage_no_args` — exit 2 and `--config` on stderr.
- `cli_usage_missing_file`, `cli_usage_exclusive` — exit 2 (exit code only).
- `cli_help` — exit 0 and `--config` on stdout.

### 8.9 Verification results and fixes made during verification

Run commands (from the repository root with Ninja and Clang on `PATH`):

```sh
./scripts/check_all.sh   # configures debug/release/asan/clang-release/clang-asan
                         # with -DOFDM_WARNINGS_AS_ERRORS=ON; ALL GREEN
```

Observed results (final, after T1–T5):

| Preset | Warnings with `-Werror` | Tests |
|---|---|---|
| `debug` (GCC 13.3.0) | 0 | 77/77 passed |
| `release` (GCC 13.3.0) | 0 | 77/77 passed |
| `asan` (GCC 13.3.0, ASan+UBSan) | 0 | 77/77 passed, no sanitizer findings |
| `clang-release` (Clang 18.1.3) | 0 | 77/77 passed |
| `clang-asan` (Clang 18.1.3, ASan+UBSan) | 0 | 77/77 passed, no sanitizer findings |

CLI behavior verified by the checker:

| Check | Result |
|---|---|
| `ofdm_sim --config configs/default.json --describe` | exit 0, matches brief §9.3 line-for-line |
| `ofdm_sim --config configs/default.json --validate-only` | exit 0, prints `OK: default` |
| `ofdm_sim --config configs/demo.json --describe` | exit 0, matches T2.4 demo table (all fields) |
| `ofdm_sim --config tests/data/bad_cp_etu.json --validate-only` | exit 1, stderr `configuration error: [V10] ...` |
| `ofdm_sim` with no arguments | exit 2, stderr contains `--config` |
| `ofdm_sim --config does/not/exist.json` | exit 2 |
| `ofdm_sim --config configs/default.json --describe --validate-only` | exit 2 |
| `ofdm_sim --help` | exit 0, stdout contains `--config` |

Checker self-test: temporarily changing `cli_reject_bad_cp`'s expected exit from 1 to 0 made the
test fail with `exit code '1', expected '0'`; the change was reverted.

Fixes made while bringing the suite to green (no frozen interface, convention, rule or golden
value changed):

1. **`tests/test_fft.cpp` (CircularConvolutionTheorem)** — the expected value originally included
   an extra `1/sqrt(N)` factor. For unitary FFTs in both directions (`Y = FFT(y)`, `X = FFT(x)`,
   plain DFT `H` of `h`), the circular convolution theorem is `Y[k] = H[k]·X[k]`, which is also
   exactly what brief section 8 specifies (`|Y[k] − H[k]·X[k]| < 1e-12`). Removed the erroneous
   scale factor; the test now passes at the specified `1e-12` tolerance.
2. **`tests/test_workspace.cpp`** — removed a top-level `const` from the test's `Workspace`
   object. The `Workspace` span accessors are non-const member functions, so they cannot be
   called on a `const Workspace`; without `const`, the test compiles and still checks the pointer
   stability of every span.
3. **`cmake/Dependencies.cmake`** — FetchContent uses pinned GitHub archive tarball URLs for the
   same tags/commit (git clones were stalling in the WSL network), with `URL_HASH SHA256` on each
   tarball for integrity.
4. **`cmake/RunAndCheck.cmake` + `CMakeLists.txt`** — replaced the old CLI test registrations
   (`WILL_FAIL` / `PASS_REGULAR_EXPRESSION`, which do not check exit codes reliably) with a
   generic checker that asserts exit code plus stdout/stderr regex or exact golden stdout; added
   `describe_default.txt` / `describe_demo.txt` golden files and 11 CLI tests. Relative
   `STDOUT_FILE` paths are resolved against `WORKDIR` inside the checker because `cmake -P`
   runs from the build directory.
5. **`-Wsign-conversion`** — added to `ofdm_warnings` for GCC parity with Clang's `-Wconversion`;
   all existing code compiled cleanly with no source edits required.
6. **Clang presets** — added `clang-release` and `clang-asan` to `CMakePresets.json`; Clang
   18.1.3 builds both with zero warnings and all tests pass. Locally Clang was installed without
   `sudo` by extracting Ubuntu `clang-18` / `libclang-cpp18` / `libllvm18` /
   `libclang-common-18-dev` / `libclang-rt-18-dev` packages under `~/.local/llvm-18`; CI installs
   Clang via apt.

---

## 9. Related documentation

### 9.1 `README.md`

- Purpose of the project and components.
- Status: **Phase 1 complete: Design Freeze (v0.1-plan)**, with an explicit note of what is
  implemented versus declared for later phases.
- Build/test commands and preset table for `debug`, `release`, `asan`, `clang-release`,
  `clang-asan` presets and `scripts/check_all.sh`.
- `ofdm_sim` usage, flags, exit codes.
- Directory table.
- Conventions summary (C2 unitary DFT, C3 Es/N0 noise variance and time-domain SNR relation).
- Links to `docs/PHASE1_DOCUMENTATION.md`, `docs/PROJECT_FILES.md`, `docs/PHASE2_PLAN.md`.

### 9.2 `THIRD_PARTY.md`

| Package | Pin | Licence | Use | Linked | SHA256 |
|---|---|---|---|---|---|
| nlohmann/json | tag `v3.11.3` | MIT | Config parsing/serialisation | yes (`ofdm_core`, public) | `0d8ef5af…94a06` |
| PocketFFT | commit `2b80f5e8f323e5c5f5aa8f4f579265d9c364728d` | BSD-3-Clause | Unitary FFT back end | yes (`ofdm_core`, private) | `32c7add1…ae2e16` |
| CLI11 | tag `v2.4.2` | BSD-3-Clause | CLI parsing | yes (`ofdm_sim` only) | `f2d893a6…4b699a` |
| GoogleTest | tag `v1.15.2` | BSD-3-Clause | Unit tests | tests only | `7b42b4d6…f02926` |

Full 64-hex SHA256 values are recorded in `THIRD_PARTY.md`; plus the statement that FFTW
(GPL-2.0-or-later) is not used.

### 9.3 `docs/assumptions.md`

Replaced with the closeout baseline text: conventions C1–C10, SNR axis (Es/N0 vs Eb/N0, overhead
associated with eta only), default frame layout, overhead, channel (3GPP EPA/EVA/ETU sample-spaced
delays and d_max = 2/10/19, ETU rejected by default under V10, Doppler correlations, demo EXP),
link-adaptation defaults, modelling assumptions A-01..A-13 (including the A-13 EVA/ETU outage
statement), and change log with Day 5 baseline and review rows.

### 9.4 `docs/PROJECT_FILES.md`

Concise inventory only: repository tree followed by one line per file (path + purpose).

### 9.5 `docs/PHASE1_DOCUMENTATION.md`

This consolidated Phase 1 documentation in Markdown (status, repository contents, conventions,
schema/validation, golden values, interfaces, implementations, tests, verification results,
related docs, intentional gaps, errata).

### 9.6 `docs/PHASE2_PLAN.md`

Superseded draft (banner at top marks it "SUPERSEDED DRAFT. Do not implement." and points to the
future `PHASE2_IMPLEMENTATION_BRIEF.md`). Content unchanged below the banner.

---

## 10. Intentional gaps (Phase 2/3)

- `LinkSimulator::runPoint` is declared and not defined; nothing calls it.
- `IModulator`, `IOfdmModulator`, `IOfdmDemodulator`, `IChannel`, `IChannelEstimator`,
  `INoiseVarianceEstimator`, `IEqualizer`, `ICqiEstimator`, `ILinkAdaptationPolicy` have no
  concrete implementations yet.
- QAM mapping, OFDM modulation/demodulation, channel convolution, estimation, equalisation,
  CQI and threshold policy remain for later phases.

---

## 11. Deviations from the implementation brief (errata)

| # | Brief said | Implemented | Reason |
|---|---|---|---|
| E1 | CMake ≥ 3.24 | CMake ≥ 3.25 | `CMakePresets.json` version 6 requires CMake 3.25 |
| E2 | `cli_reject_bad_cp` with `WILL_FAIL` + `PASS_REGULAR_EXPRESSION` | `RunAndCheck.cmake` | CTest inverts a regex pass under `WILL_FAIL`; the brief's combination could never pass |
| E3 | `cli_describe_default`: exit 0 + regex | exact golden-file comparison + exit code | `PASS_REGULAR_EXPRESSION` ignores the exit code |
| E4 | §0.3 table: "Seventeen headers" | 20 headers | the brief's own §5 defines 20; the table was miscounted |
| E5 | warnings flag list | `-Wsign-conversion` added | GCC parity with Clang's `-Wconversion` |
| E6 | git FetchContent | pinned archive tarballs + `URL_HASH SHA256` | network reliability; integrity pinned by hash |
| E7 | T2.1 checker reads relative `STDOUT_FILE` directly | resolved against `WORKDIR` before `file(READ)` | `cmake -P` runs in the build directory, not the source `WORKDIR` |
