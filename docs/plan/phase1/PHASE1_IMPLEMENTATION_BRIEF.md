# Phase 1 Implementation Brief: Architecture, Toolchain, Interfaces, PocketFFT

**Project:** OFDM-based wireless link-level simulator with adaptive modulation (`ofdm_core` library + `ofdm_sim` CLI)
**Phase / WBS:** Phase 1 (Days 1–5), WBS 1.3–1.4. Gates: **DP1** (Day 3, FFT library + config format) and **DP2** (Day 5, Design Freeze)
**Audience:** a coding agent. Every requirement below is mandatory unless marked *optional*.
**Normative reference:** `OFDM-AMC-SPEC-001` (system model). Equation tags such as `[GRID-1]` refer to it and are reproduced here where needed.

---

## 0. Read this first

### 0.1 Goal
Deliver a repository that:

1. builds with zero warnings under GCC ≥ 12 and Clang ≥ 15;
2. passes `ctest` in the `debug`, `release` and `asan` presets;
3. contains **every frozen interface** of the simulator; and
4. contains working implementations of exactly the Phase 1 components:
   - unitary FFT (PocketFFT),
   - deterministic RNG,
   - `SimConfig` loading and validation, plus derived quantities,
   - `FrameLayout` with PN9 pilots,
   - 3GPP power-delay profile tables,
   - `Workspace`,
   - feedback queue and metric accumulator,
   - the `LinkSimulator` constructor (dependency-injection check),
   - the `ofdm_sim` CLI (`--describe` / `--validate-only`).

### 0.2 Rules for the agent
- **Do not implement Phase 2/3 algorithms**: QAM mapping, OFDM modulation, channel convolution, estimation, equalisation, CQI and policy. Their interfaces are declared here; their implementations come later.
- **Do not change** any frozen value in §3 or any interface signature in §5. If something seems wrong, stop and report it. Do not silently "fix" it.
- **Add no dependencies** beyond those in §2.2.
- All numerical code uses `double` / `std::complex<double>`.
- Every source file starts with a one-line comment naming its purpose and the spec tags it implements.
- If a test in §8 cannot pass as specified, stop and report the observed value. Do not loosen the tolerance.

### 0.3 Deviations from the original Phase 1 prompt (and why)

| Original prompt | This brief | Reason |
|---|---|---|
| Seed per SNR point = `base_seed + point_index` | `std::seed_seq{base_lo, base_hi, idx_lo, idx_hi}` | `base+index` makes streams collide: seed 1/point 1 == seed 2/point 0. Results from different seeds would then not be independent. |
| Parseval "within `1e-12`" | **relative** error ≤ `1e-12` | Energy of an N=1024 block is ≈1024. An absolute `1e-12` sits at the edge of double rounding and is flaky. |
| Seven interfaces listed | Seventeen headers (§5) | Design Freeze must freeze *every* interface that `LinkSimulator` depends on: OFDM mod/demod, noise estimator, CQI, feedback, metrics, workspace, frame layout. |
| `η ≈ 0.817` | `η = 0.8175` (exact: 175/200 · 256/274 = 0.817518…) | Exact value is asserted in tests. |
| `SimConfig` "immutable after loading" | Loader returns `std::shared_ptr<const SimConfig>` (`ConfigPtr`) | Immutability is enforced by the type system, not by convention. |
| Tests in `test_fft.cpp`, `test_config.cpp` | Seven test files + CLI tests (§8) | Each implemented component needs its own tests to pass DP1/DP2. |

---

## 1. Repository layout (create exactly this)

```text
ofdm-amc/
├── CMakeLists.txt
├── CMakePresets.json
├── cmake/
│   └── Dependencies.cmake
├── .clang-format
├── .gitignore
├── .github/workflows/ci.yml
├── README.md
├── THIRD_PARTY.md
├── configs/
│   ├── default.json
│   └── demo.json
├── docs/
│   └── assumptions.md
├── include/ofdm/
│   ├── core/      types.hpp  conventions.hpp  rng.hpp  config.hpp  workspace.hpp
│   ├── dsp/       ifft_engine.hpp  pocketfft_engine.hpp
│   ├── phy/       frame_layout.hpp  imodulator.hpp  iofdm.hpp
│   ├── channel/   ichannel.hpp  pdp.hpp
│   ├── rx/        ichannel_estimator.hpp  inoise_estimator.hpp  iequalizer.hpp
│   ├── link/      icqi_estimator.hpp  ilink_adaptation_policy.hpp  feedback_channel.hpp
│   └── sim/       metrics.hpp  link_simulator.hpp
├── src/
│   ├── core/      config.cpp  workspace.cpp
│   ├── dsp/       pocketfft_engine.cpp
│   ├── phy/       frame_layout.cpp
│   ├── channel/   pdp.cpp
│   ├── sim/       link_simulator.cpp
│   └── main.cpp                      # ofdm_sim CLI (not part of the library)
├── tests/
│   ├── test_fft.cpp  test_config.cpp  test_rng.cpp  test_frame_layout.cpp
│   ├── test_pdp.cpp  test_workspace.cpp  test_interfaces.cpp
│   └── data/   bad_cp_etu.json  unknown_key.json  not_json.json
└── scripts/
    └── check_all.sh                  # configure + build + test all presets
```

---

## 2. Toolchain

### 2.1 Compilers and flags
- C++20, `CMAKE_CXX_EXTENSIONS OFF`, `CMAKE_EXPORT_COMPILE_COMMANDS ON`.
- Warnings on **project targets only** (not on third-party code), via an `INTERFACE` target `ofdm_warnings`:
  `-Wall -Wextra -Wpedantic -Wconversion -Wshadow -Wnon-virtual-dtor`.
- Option `OFDM_WARNINGS_AS_ERRORS` (default `OFF`; `ON` in CI) adds `-Werror`.
- Option `OFDM_ENABLE_SANITIZERS` adds `-fsanitize=address,undefined -fno-omit-frame-pointer` to compile **and** link options.
- Option `OFDM_BUILD_TESTS` (default `ON`).

### 2.2 Dependencies (FetchContent, pinned)

| Package | Pin | Licence | Notes |
|---|---|---|---|
| nlohmann/json | tag `v3.11.3` | MIT | set `JSON_BuildTests OFF` |
| PocketFFT (C++ header-only) | branch `cpp`, commit `2b80f5e8f323e5c5f5aa8f4f579265d9c364728d` | BSD-3-Clause | No CMake project. Create `add_library(pocketfft INTERFACE)` with `target_include_directories(... SYSTEM INTERFACE <src dir>)` and `target_compile_definitions(... INTERFACE POCKETFFT_NO_MULTITHREADING)`. Header: `pocketfft_hdronly.h`. |
| CLI11 | tag `v2.4.2` | BSD-3-Clause | linked only by `ofdm_sim` |
| GoogleTest | tag `v1.15.2` | BSD-3-Clause | only when `OFDM_BUILD_TESTS`; `INSTALL_GTEST OFF` |

Mark PocketFFT's include directory `SYSTEM` so its headers do not trigger `-Wconversion` warnings.

### 2.3 Targets
- `ofdm_core` (static library): all `src/**/*.cpp` **except** `src/main.cpp`. It links `nlohmann_json::nlohmann_json` PUBLIC and `pocketfft` + `ofdm_warnings` PRIVATE.
- `ofdm_sim` (executable): `src/main.cpp`, linking `ofdm_core`, `CLI11::CLI11` and `ofdm_warnings`.
- `unit_tests`: all `tests/*.cpp`, linking `GTest::gtest_main`, `ofdm_core` and `ofdm_warnings`. Use `gtest_discover_tests`. Compile definitions:
  - `OFDM_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"`, so tests can find `configs/` and `tests/data/`.

### 2.4 CLI tests registered with `add_test`

| Name | Command | Expectation |
|---|---|---|
| `cli_validate_default` | `ofdm_sim --config configs/default.json --validate-only` | exit 0 |
| `cli_validate_demo` | `ofdm_sim --config configs/demo.json --validate-only` | exit 0 |
| `cli_describe_default` | `ofdm_sim --config configs/default.json --describe` | exit 0; `PASS_REGULAR_EXPRESSION "efficiency eta +0\\.8175"` |
| `cli_reject_bad_cp` | `ofdm_sim --config tests/data/bad_cp_etu.json --validate-only` | `WILL_FAIL TRUE`; stderr contains `[V10]` |
| `cli_usage_error` | `ofdm_sim` (no arguments) | `WILL_FAIL TRUE` |

### 2.5 `CMakePresets.json`
Version 6, Ninja generator, `binaryDir = ${sourceDir}/build/${presetName}`.

| Configure preset | Cache variables |
|---|---|
| `debug` | `CMAKE_BUILD_TYPE=Debug` |
| `release` | `CMAKE_BUILD_TYPE=Release` |
| `asan` | `CMAKE_BUILD_TYPE=Debug`, `OFDM_ENABLE_SANITIZERS=ON` |

Add matching build and test presets, with `output.outputOnFailure = true`.

---

## 3. Frozen decisions (normative)

### 3.1 Conventions

| ID | Convention |
|---|---|
| C1 | Indices start at 0. Frame grids are row-major `[symbol][fft_bin]`. |
| C2 | **Unitary DFT** in both directions: `X[k] = N^{-1/2} Σ x[n] e^{-j2πkn/N}`, `x[n] = N^{-1/2} Σ X[k] e^{+j2πkn/N}`. `[DFT-1]` |
| C3 | **SNR = Es/N0 per data subcarrier**, with unit-energy symbols. Noise variance per time sample and per subcarrier is `σ² = 10^(−SNR_dB/10)`. `[SNR-1]` |
| C4 | All constellations and the pilot sequence have unit average energy. |
| C5 | `w ~ CN(0, σ²)`: real and imaginary parts are i.i.d. `N(0, σ²/2)`. |
| C6 | Bits are MSB-first, stored one per `uint8_t` (values 0/1). |
| C7 | CRC-16/CCITT-FALSE: poly `0x1021`, init `0xFFFF`, no reflection, xorout `0`; check value `"123456789"` → `0x29B1`. |
| C8 | SI units; dB = `10·log10` of power ratios. |
| C9 | Real-to-integer rounding is **half away from zero** (`std::lround`). |
| C10 | Randomness: one independent stream per (base seed, SNR-point index), via `std::seed_seq` (§6.2). |

### 3.2 Default PHY parameters and frame layout

| Parameter | Default | Demo profile |
|---|---|---|
| `n_fft` (N) | 256 | 64 |
| `subcarrier_spacing_hz` (Δf) | 15000.0 | 15000.0 |
| `n_active_subcarriers` (K) | 200 | 52 |
| `n_cp` | 18 | 16 |
| `n_symbols_per_frame` | 14 | 14 |
| `pilot_spacing` (D_f) | 8 | 4 |
| `payload_bits_per_packet` | 1024 (+16 CRC = 1040) | 1024 |
| channel | TDL `EPA`, `doppler_hz` 70 | TDL `EXP` (5 taps, decay 1.5), 70 Hz |

**Frame layout.** These sets are computed once by `FrameLayout`.
- `[GRID-1]` Active position `a = 0..K−1` has logical frequency index `ℓ_a = a − K/2` for `a < K/2`, and `ℓ_a = a − K/2 + 1` otherwise. DC (`ℓ = 0`) is never active. Its FFT bin is `b_a = ℓ_a mod N`, which is non-negative.
- `[GRID-2]` Pilot positions are `P = {a : a mod D_f = 0}`. Data positions `D` are the remaining positions in ascending order. Null bins `N_set` are all FFT bins not in `{b_a}`, in ascending order; this set includes DC.
- `[GRID-3]` Data resource elements are ordered `n = m·|D| + i` (symbol `m`, `i`-th data position). Pilots occupy the same bins in every symbol.
- `[PN-1]` PN9 m-sequence: `s[i+9] = s[i+5] XOR s[i]`, with `s[0..8] = 1`. The output is `pn[n] = s[n+9]`, i.e. the 9 seed bits are not output. Period 511, with 256 ones per period.
- `[PN-2]` Pilot `j`: `c_j = ((1 − 2·pn[2j]) + j·(1 − 2·pn[2j+1])) / √2`.

**Overhead (default profile):** 25 pilots, 175 data subcarriers and 56 null bins (DC + 55 guard) per symbol; 2450 data resource elements per frame.
`η = (175/200) · (256/274) = 0.8175` (pilot overhead 12.5 %, CP overhead 6.57 %).

### 3.3 Error-rate target and link-adaptation defaults (frozen at DP2, used from Phase 3)
`target_per = 0.10` on 1040-bit packets, evaluated on EPA. Further defaults: `margin_db = 2.0`, `hysteresis_db = 1.0`, `feedback_delay_frames = 1`.

### 3.4 Power-delay profiles `[CH-1]`
These are the 3GPP TS 36.104 Annex B tables. Delays are converted with `d = lround(τ · F_s)`, co-located taps are merged by summing their linear powers, and the result is normalised so that `Σ P = 1`.

| Profile | Delays (ns) | Relative powers (dB) |
|---|---|---|
| EPA | 0, 30, 70, 90, 110, 190, 410 | 0, −1, −2, −3, −8, −17.2, −20.8 |
| EVA | 0, 30, 150, 310, 370, 710, 1090, 1730, 2510 | 0, −1.5, −1.4, −3.6, −0.6, −9.1, −7, −12, −16.9 |
| ETU | 0, 50, 120, 200, 230, 500, 1600, 2300, 5000 | −1, −1, −1, 0, 0, 0, −3, −5, −7 |

The exponential profile `EXP` is `P_l ∝ exp(−l/λ)` for `l = 0..L_exp−1`, normalised.
Inter-frame correlation: `ρ = J0(2π · f_D · T_frame)` `[CH-2]`, with `T_frame = N_sym · (N + N_cp) / F_s`.

---

## 4. Configuration schema (`configs/default.json`)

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

`configs/demo.json` is identical except for:
- `profile: "demo"`, `seed: 7`;
- `ofdm`: `n_fft 64`, `n_active_subcarriers 52`, `n_cp 16`, `pilot_spacing 4`;
- `channel`: `pdp "EXP"`, `exp_taps 5`, `exp_decay_samples 1.5`;
- `sweep`: `snr_db [0, 30, 3]`, `min_packet_errors 50`, `min_frames 100`, `max_frames 5000`;
- `output.dir "results/demo"`.

### 4.1 Parsing rules
- Every key is optional, and missing keys take the defaults above.
- **Unknown keys at any level are errors.** The message is `unknown key '<section>.<key>'`. This catches typos such as `n_cp_len`.
- `rho < 0` means "derive from Doppler"; `0 ≤ rho ≤ 1` overrides it.
- `fixed_modulation` ∈ {4, 16, 64}.
- `crc` must equal `"crc16_ccitt"` when present.
- JSON parse errors, type errors and missing files are rethrown as `ofdm::ConfigError` with a descriptive message.

### 4.2 Validation rules
A failure throws `ConfigError`, and the message starts with the rule ID, e.g. `"[V10] cyclic prefix too short: N_CP = 18 < L - 1 = 19"`.

| Rule | Constraint |
|---|---|
| V1 | `n_fft ≥ 16` |
| V2 | `n_active_subcarriers` even and `2 ≤ K ≤ n_fft − 2` |
| V3 | `0 ≤ n_cp ≤ n_fft` |
| V4 | `n_symbols_per_frame ≥ 1` |
| V5 | `pilot_spacing ≥ 1` and `ceil(K / D_f) ≥ 2` |
| V6 | `subcarrier_spacing_hz > 0` |
| V7 | `payload_bits_per_packet > 0` and a multiple of 8 |
| V8 | at least one QPSK packet per frame: `2 · N_sym · |D| ≥ payload + 16` |
| V9 | `channel.type ∈ {awgn, tdl}`; `pdp ∈ {EPA, EVA, ETU, EXP}`; `exp_taps ≥ 1`; `exp_decay_samples > 0`; `doppler_hz ≥ 0`; `rho ≤ 1` |
| V10 | `n_cp ≥ d_max` (largest tap delay in samples at `F_s = N·Δf`), unless `allow_isi` is `true` |
| V11 | if `estimator ≠ perfect`: `D_f · (d_max + 1) ≤ n_fft` (frequency-domain sampling theorem) |
| V12 | `estimator ∈ {perfect, ls_linear, lmmse}`; `equalizer ∈ {zf, mmse, mmse_unbiased}`; `noise_variance ∈ {genie, null_bins}`; `zf_floor > 0` |
| V13 | `policy ∈ {fixed, threshold}`; `0 < target_per < 1`; `hysteresis_db ≥ 0`; `margin_db` finite; `0 ≤ feedback_delay_frames ≤ 10` |
| V14 | `snr_db` has exactly 3 elements `[start, stop, step]` with `step > 0` and `stop ≥ start`; `min_packet_errors ≥ 1`; `min_frames ≥ 1`; `max_frames ≥ min_frames` |

`snrPoints()` returns `start + i·step` for `i = 0 .. floor((stop − start)/step + 1e-9)`.

### 4.3 Derived quantities (`derive()`)
`F_s = N·Δf`, `T_s = 1/F_s`, `T_u = N·T_s`, `T_cp = N_cp·T_s`, `T_sym = (N + N_cp)·T_s`, `T_frame = N_sym·T_sym`, occupied bandwidth `K·Δf`.
`n_pilot = ceil(K/D_f)`, `n_data = K − n_pilot`, `n_null = N − K`, `data_re = N_sym·n_data`.
`η = (n_data/K) · N/(N + N_cp)`. `ρ` per §3.4. `d_max` per §3.4.

For each modulation `M ∈ {4, 16, 64}`:
- `bits = data_re · log2(M)`
- `packets = floor(bits / 1040)`
- `padding = bits − 1040·packets`
- `peak_goodput = packets · 1024 / T_frame`
- `peak_SE = peak_goodput / (K·Δf)`

---

## 5. Frozen interfaces: header contents

Create these headers **exactly**. Formatting may follow `.clang-format`, but signatures and semantics must not change. Every header is self-contained and has `#pragma once`.

### 5.1 `include/ofdm/core/types.hpp`
```cpp
// Basic types shared by every module. Spec: conventions C1, C6.
#pragma once
#include <complex>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

namespace ofdm {

using cf64 = std::complex<double>;
using CVec = std::vector<cf64>;
using RVec = std::vector<double>;
using Bits = std::vector<std::uint8_t>;  // one bit per byte, values 0/1

/// Constellations of the MVP. The enumerator value is the constellation size M.
enum class Modulation : int { QPSK = 4, QAM16 = 16, QAM64 = 64 };

inline constexpr int kNumModulations = 3;

constexpr int order(Modulation m) noexcept { return static_cast<int>(m); }

constexpr int bitsPerSymbol(Modulation m) noexcept {
    switch (m) {
        case Modulation::QPSK: return 2;
        case Modulation::QAM16: return 4;
        case Modulation::QAM64: return 6;
    }
    return 0;
}

/// 0, 1, 2 for QPSK, 16-QAM, 64-QAM (index into per-modulation arrays).
constexpr int modulationIndex(Modulation m) noexcept { return bitsPerSymbol(m) / 2 - 1; }

constexpr Modulation modulationFromIndex(int i) noexcept {
    return i <= 0 ? Modulation::QPSK : (i == 1 ? Modulation::QAM16 : Modulation::QAM64);
}

inline std::string toString(Modulation m) {
    switch (m) {
        case Modulation::QPSK: return "QPSK";
        case Modulation::QAM16: return "16-QAM";
        case Modulation::QAM64: return "64-QAM";
    }
    return "?";
}

/// Invalid configuration. Raised at start-up, never inside the frame loop.
/// The message starts with the rule ID, e.g. "[V10] ...".
struct ConfigError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

}  // namespace ofdm
```

### 5.2 `include/ofdm/core/conventions.hpp`
```cpp
// Normative numerical conventions. Spec: C2, C3, C4, C7, C9 and [SNR-1].
#pragma once
#include <cmath>
#include <cstddef>

namespace ofdm::conv {

inline constexpr int kCrcBits = 16;              // C7: CRC-16/CCITT-FALSE
inline constexpr unsigned kCrcPoly = 0x1021u;
inline constexpr unsigned kCrcInit = 0xFFFFu;
inline constexpr unsigned kCrcCheck = 0x29B1u;   // CRC of ASCII "123456789"

/// [SNR-1] sigma^2 = 10^(-SNR_dB/10): unit-energy symbols, unitary DFT.
inline double noiseVarianceFromSnrDb(double snrDb) { return std::pow(10.0, -snrDb / 10.0); }
inline double dbToLin(double db) { return std::pow(10.0, db / 10.0); }
inline double linToDb(double x) { return 10.0 * std::log10(x); }

/// C2: 1/sqrt(N), applied in BOTH transform directions.
inline double unitaryScale(std::size_t n) { return 1.0 / std::sqrt(static_cast<double>(n)); }

/// C4: unnormalised square-QAM energy E0 = 2(M-1)/3.
inline double qamEnergy(int M) { return 2.0 * (M - 1) / 3.0; }

/// C9: round half away from zero.
inline long roundHalfAway(double x) { return std::lround(x); }

}  // namespace ofdm::conv
```

### 5.3 `include/ofdm/core/rng.hpp` (implemented header-only; see §6.2)
```cpp
// Deterministic random streams. Spec: C5, C10.
#pragma once
#include <cmath>
#include <cstdint>
#include <random>
#include <span>

#include "ofdm/core/types.hpp"

namespace ofdm {

/// One independent stream per (baseSeed, streamId). Never derive streams as baseSeed + index.
class Rng {
public:
    Rng(std::uint64_t baseSeed, std::uint64_t streamId);

    void bits(std::span<std::uint8_t> out);              // uniform 0/1
    double normal();                                      // N(0, 1)
    void addCawgn(std::span<cf64> x, double variance);    // x += CN(0, variance)   (C5)
    std::mt19937_64& engine() noexcept { return eng_; }

private:
    std::mt19937_64 eng_;
    std::normal_distribution<double> norm_{0.0, 1.0};
};

}  // namespace ofdm
```

### 5.4 `include/ofdm/core/config.hpp`
```cpp
// Configuration schema, validation (V1-V14) and derived quantities.
#pragma once
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include <nlohmann/json_fwd.hpp>

#include "ofdm/core/types.hpp"

namespace ofdm {

struct OfdmParams {
    int nFft = 256;
    int nActiveSubcarriers = 200;
    int nCp = 18;
    int nSymbolsPerFrame = 14;
    int pilotSpacing = 8;
    double subcarrierSpacingHz = 15000.0;
};

struct PacketParams {
    int payloadBitsPerPacket = 1024;
    static constexpr int kCrcBits = 16;
    int packetBits() const noexcept { return payloadBitsPerPacket + kCrcBits; }
};

struct ChannelParams {
    std::string type = "tdl";          // awgn | tdl
    std::string pdp = "EPA";           // EPA | EVA | ETU | EXP
    int expTaps = 5;
    double expDecaySamples = 1.0;
    double dopplerHz = 70.0;
    double rho = -1.0;                 // < 0: derive from Doppler; [0, 1]: override
    bool allowIsi = false;             // negative tests only
};

struct ReceiverParams {
    std::string estimator = "ls_linear";      // perfect | ls_linear | lmmse
    std::string equalizer = "zf";             // zf | mmse | mmse_unbiased
    std::string noiseVariance = "null_bins";  // genie | null_bins
    double zfFloor = 1e-12;
};

struct LinkAdaptationParams {
    std::string policy = "threshold";         // fixed | threshold
    Modulation fixedModulation = Modulation::QPSK;
    double targetPer = 0.10;
    double marginDb = 2.0;
    double hysteresisDb = 1.0;
    int feedbackDelayFrames = 1;
};

struct SweepParams {
    std::vector<double> snrDb{0.0, 36.0, 1.0};   // [start, stop, step]
    std::int64_t minPacketErrors = 100;
    std::int64_t minFrames = 200;
    std::int64_t maxFrames = 200000;
};

struct SimConfig {
    std::string profile = "default";
    std::uint64_t seed = 20261215;
    OfdmParams ofdm;
    PacketParams packet;
    ChannelParams channel;
    ReceiverParams receiver;
    LinkAdaptationParams la;
    SweepParams sweep;
    std::string outputDir = "results/default";
};

/// Immutable, shared configuration. Every consumer holds a ConfigPtr.
using ConfigPtr = std::shared_ptr<const SimConfig>;

ConfigPtr loadConfig(const std::filesystem::path& file);   // throws ConfigError
ConfigPtr configFromJson(const nlohmann::json& j);         // parse + validate; throws ConfigError
nlohmann::json toJson(const SimConfig& c);
void validate(const SimConfig& c);                          // V1..V14; throws ConfigError
std::vector<double> snrPoints(const SimConfig& c);

/// Largest tap delay d_max in samples at F_s (0 for AWGN).
int maxDelaySamples(const ChannelParams& ch, double fsHz);

struct Derived {
    double fsHz, tsS, tUsefulS, tCpS, tSymbolS, tFrameS, occupiedBwHz;
    int nPilot, nData, nNull, dataRePerFrame;
    double efficiency;
    double rho;
    int channelMaxDelay;
    struct PerMod {
        Modulation m;
        int bitsPerFrame, packetsPerFrame, paddingBits;
        double peakGoodputBps, peakSe;
    };
    std::vector<PerMod> perMod;   // QPSK, 16-QAM, 64-QAM
};
Derived derive(const SimConfig& c);

}  // namespace ofdm
```

### 5.5 `include/ofdm/core/workspace.hpp`
```cpp
// Pre-allocated per-frame buffers: zero allocations in the hot loop.
#pragma once
#include <cstdint>
#include <span>
#include <vector>

#include "ofdm/core/types.hpp"
#include "ofdm/phy/frame_layout.hpp"

namespace ofdm {

/// All buffers one frame needs, sized once from the FrameLayout for the largest constellation.
/// Use one Workspace per thread (or per SNR point). Spans stay valid for the Workspace's lifetime.
class Workspace {
public:
    explicit Workspace(const FrameLayout& layout);
    Workspace(const Workspace&) = delete;
    Workspace& operator=(const Workspace&) = delete;
    Workspace(Workspace&&) noexcept = default;
    Workspace& operator=(Workspace&&) noexcept = default;

    std::span<std::uint8_t> txBits() noexcept { return txBits_; }    // dataRePerFrame * 6
    std::span<std::uint8_t> rxBits() noexcept { return rxBits_; }    // dataRePerFrame * 6
    std::span<cf64> dataSymbols() noexcept { return dataSyms_; }     // dataRePerFrame
    std::span<cf64> txGrid() noexcept { return txGrid_; }            // nSym * nFft
    std::span<cf64> txTime() noexcept { return txTime_; }            // samplesPerFrame
    std::span<cf64> rxTime() noexcept { return rxTime_; }            // samplesPerFrame
    std::span<cf64> rxGrid() noexcept { return rxGrid_; }            // nSym * nFft
    std::span<cf64> channelEstimate() noexcept { return hEst_; }     // nSym * nActive
    std::span<cf64> equalized() noexcept { return xHat_; }           // dataRePerFrame
    std::span<double> postSnr() noexcept { return postSnr_; }        // dataRePerFrame
    std::span<cf64> fftScratch() noexcept { return scratch_; }       // nFft

private:
    Bits txBits_, rxBits_;
    CVec dataSyms_, txGrid_, txTime_, rxTime_, rxGrid_, hEst_, xHat_, scratch_;
    RVec postSnr_;
};

}  // namespace ofdm
```

### 5.6 `include/ofdm/dsp/ifft_engine.hpp`
```cpp
// Unitary DFT behind an interface. Spec: C2, [DFT-1]. DP1 selects PocketFFT.
#pragma once
#include <cstddef>
#include <span>

#include "ofdm/core/types.hpp"

namespace ofdm {

/// forward: X[k] = N^{-1/2} sum_n x[n] e^{-j 2 pi k n / N}
/// inverse: x[n] = N^{-1/2} sum_k X[k] e^{+j 2 pi k n / N}
/// in.size() == out.size() == size(), else std::invalid_argument. In-place calls are allowed.
class IFftEngine {
public:
    virtual ~IFftEngine() = default;
    virtual std::size_t size() const noexcept = 0;
    virtual void forward(std::span<const cf64> in, std::span<cf64> out) const = 0;
    virtual void inverse(std::span<const cf64> in, std::span<cf64> out) const = 0;
};

}  // namespace ofdm
```

### 5.7 `include/ofdm/dsp/pocketfft_engine.hpp`
```cpp
// Factory for the FFT back end (DP1: "pocketfft").
#pragma once
#include <cstddef>
#include <memory>
#include <string_view>

#include "ofdm/dsp/ifft_engine.hpp"

namespace ofdm {

/// Throws ConfigError if n < 2 or the back end is unknown.
std::unique_ptr<IFftEngine> makeFftEngine(std::size_t n, std::string_view backend = "pocketfft");

}  // namespace ofdm
```

### 5.8 `include/ofdm/phy/frame_layout.hpp`
```cpp
// Resource-grid layout and pilots. Spec: [GRID-1..3], [PN-1..2].
#pragma once
#include <vector>

#include "ofdm/core/config.hpp"
#include "ofdm/core/types.hpp"

namespace ofdm {

class FrameLayout {
public:
    explicit FrameLayout(const OfdmParams& p);

    int nFft() const noexcept { return nFft_; }
    int nActive() const noexcept { return static_cast<int>(activeBins_.size()); }
    int nSymbols() const noexcept { return nSym_; }
    int cpLen() const noexcept { return nCp_; }

    const std::vector<int>& logicalIndex() const noexcept { return logical_; }     // l_a
    const std::vector<int>& activeBins() const noexcept { return activeBins_; }    // b_a
    const std::vector<int>& pilotPositions() const noexcept { return pilotPos_; }  // P
    const std::vector<int>& dataPositions() const noexcept { return dataPos_; }    // D
    const std::vector<int>& nullBins() const noexcept { return nullBins_; }
    const CVec& pilotSymbols() const noexcept { return pilots_; }                  // c_j

    int dataRePerSymbol() const noexcept { return static_cast<int>(dataPos_.size()); }
    int dataRePerFrame() const noexcept { return nSym_ * dataRePerSymbol(); }
    int samplesPerSymbol() const noexcept { return nFft_ + nCp_; }
    int samplesPerFrame() const noexcept { return nSym_ * samplesPerSymbol(); }

private:
    int nFft_, nSym_, nCp_;
    std::vector<int> logical_, activeBins_, pilotPos_, dataPos_, nullBins_;
    CVec pilots_;
};

Bits pn9(int nBits);               // [PN-1]
CVec pilotSequence(int nPilots);   // [PN-2]

}  // namespace ofdm
```

### 5.9 `include/ofdm/phy/imodulator.hpp`
```cpp
// Gray-mapped square QAM. Spec: [MAP-1], [MAP-2]. Implementation: Phase 2 (WBS 2.2).
#pragma once
#include <cstdint>
#include <span>

#include "ofdm/core/types.hpp"

namespace ofdm {

class IModulator {
public:
    virtual ~IModulator() = default;
    virtual Modulation modulation() const noexcept = 0;
    int bitsPerSymbol() const noexcept { return ofdm::bitsPerSymbol(modulation()); }
    /// bits.size() == syms.size() * bitsPerSymbol(); unit average energy.
    virtual void map(std::span<const std::uint8_t> bits, std::span<cf64> syms) const = 0;
    /// Minimum-distance hard decision by independent I/Q slicing.
    virtual void demapHard(std::span<const cf64> syms, std::span<std::uint8_t> bits) const = 0;
};

}  // namespace ofdm
```

### 5.10 `include/ofdm/phy/iofdm.hpp`
```cpp
// OFDM modulator / demodulator. Spec: [GRID-3], [OFDM-1..3]. Implementation: Phase 2 (WBS 2.3-2.4).
#pragma once
#include <span>

#include "ofdm/core/types.hpp"

namespace ofdm {

class IOfdmModulator {
public:
    virtual ~IOfdmModulator() = default;
    /// Data symbols (data-RE order) + pilots -> grid [nSym][nFft]; zeros on null bins.
    virtual void buildGrid(std::span<const cf64> dataSyms, std::span<cf64> grid) const = 0;
    /// Unitary IFFT per symbol, prepend CP, serialise -> nSym * (nFft + nCp) samples.
    virtual void modulate(std::span<const cf64> grid, std::span<cf64> timeSignal) const = 0;
};

class IOfdmDemodulator {
public:
    virtual ~IOfdmDemodulator() = default;
    /// Drop the first nCp samples of each symbol, unitary FFT per symbol -> grid [nSym][nFft].
    virtual void demodulate(std::span<const cf64> timeSignal, std::span<cf64> grid) const = 0;
};

}  // namespace ofdm
```

### 5.11 `include/ofdm/channel/ichannel.hpp`
```cpp
// Channel model. Spec: [CH-3..5]. Implementation: Phase 2 (WBS 2.5-2.6).
#pragma once
#include <span>

#include "ofdm/core/rng.hpp"
#include "ofdm/core/types.hpp"

namespace ofdm {

class IChannel {
public:
    virtual ~IChannel() = default;
    /// AR(1) evolution of the taps by one frame (no-op for AWGN).
    virtual void advanceFrame(Rng& rng) = 0;
    /// y[n] = sum_l h_l x[n - d_l], zero initial state per frame. Noise is added separately.
    virtual void apply(std::span<const cf64> x, std::span<cf64> y) const = 0;
    /// H[k] = sum_l h_l exp(-j 2 pi k d_l / N), k = 0..N-1 (plain, non-unitary DFT of the taps).
    virtual void frequencyResponse(std::span<cf64> H) const = 0;
    virtual int maxDelay() const noexcept = 0;
};

}  // namespace ofdm
```

### 5.12 `include/ofdm/channel/pdp.hpp` (implemented in Phase 1)
```cpp
// Power-delay profiles and Doppler correlation. Spec: [CH-1], [CH-2].
#pragma once
#include <string>
#include <vector>

namespace ofdm {

/// Sample-spaced PDP: ascending integer delays d_l, powers P_l with sum 1.
struct PowerDelayProfile {
    std::vector<int> delays;
    std::vector<double> powers;
    int maxDelay() const { return delays.empty() ? 0 : delays.back(); }
};

PowerDelayProfile samplePdp3gpp(const std::string& name, double fsHz);   // EPA | EVA | ETU
PowerDelayProfile exponentialPdp(int nTaps, double decaySamples);
double besselJ0(double x);                                               // portable J0
double rhoFromDoppler(double dopplerHz, double tFrameS);                 // J0(2 pi fD T)

}  // namespace ofdm
```

### 5.13 `include/ofdm/rx/ichannel_estimator.hpp`
```cpp
// Channel estimation. Spec: [EST-1..3]. Implementation: Phase 3 (WBS 3.1-3.2).
#pragma once
#include <span>

#include "ofdm/core/types.hpp"

namespace ofdm {

class IChannelEstimator {
public:
    virtual ~IChannelEstimator() = default;
    /// rxGrid [nSym][nFft] -> estimate on active positions [nSym][nActive].
    /// LS at pilots + linear interpolation over the frequency index l (NOT the active position).
    virtual void estimate(std::span<const cf64> rxGrid, std::span<cf64> hEst) = 0;
};

}  // namespace ofdm
```

### 5.14 `include/ofdm/rx/inoise_estimator.hpp`
```cpp
// Noise-variance estimation. Spec: [NV-1]. Implementation: Phase 3 (WBS 3.3).
#pragma once
#include <span>

#include "ofdm/core/types.hpp"

namespace ofdm {

class INoiseVarianceEstimator {
public:
    virtual ~INoiseVarianceEstimator() = default;
    /// Mean |Y|^2 over the null bins of all symbols (or the true sigma^2 in genie mode).
    virtual double estimate(std::span<const cf64> rxGrid) const = 0;
};

}  // namespace ofdm
```

### 5.15 `include/ofdm/rx/iequalizer.hpp`
```cpp
// One-tap equalisation. Spec: [EQ-1..4]. Implementation: Phase 3 (WBS 3.3).
#pragma once
#include <span>

#include "ofdm/core/types.hpp"

namespace ofdm {

class IEqualizer {
public:
    virtual ~IEqualizer() = default;
    /// Y, H: data REs in data-RE order. Outputs X_hat and gamma_k = |H|^2 / noiseVar.
    virtual void equalize(std::span<const cf64> Y, std::span<const cf64> H, double noiseVar,
                          std::span<cf64> xHat, std::span<double> postSnr) const = 0;
};

}  // namespace ofdm
```

### 5.16 `include/ofdm/link/icqi_estimator.hpp`, `ilink_adaptation_policy.hpp`, `feedback_channel.hpp`
```cpp
// link/icqi_estimator.hpp -- Effective SNR. Spec: [LA-3]. Implementation: Phase 3 (WBS 3.5).
#pragma once
#include <span>

#include "ofdm/core/types.hpp"

namespace ofdm {

class ICqiEstimator {
public:
    virtual ~ICqiEstimator() = default;
    /// gamma_eff,M = f_M^{-1}( mean_k f_M(gamma_k) ) in dB; f_M = exact AWGN BER of Gray M-QAM.
    virtual double effectiveSnrDb(std::span<const double> postSnr, Modulation m) const = 0;
};

}  // namespace ofdm
```
```cpp
// link/ilink_adaptation_policy.hpp -- Threshold policy. Spec: [LA-4]. Implementation: Phase 3 (WBS 3.5).
#pragma once
#include <span>

#include "ofdm/core/types.hpp"

namespace ofdm {

class ILinkAdaptationPolicy {
public:
    virtual ~ILinkAdaptationPolicy() = default;
    virtual void reset() = 0;                                         // state <- QPSK
    virtual Modulation select(std::span<const double> postSnr) = 0;   // called once per frame
};

}  // namespace ofdm
```
```cpp
// link/feedback_channel.hpp -- Delayed, error-free decision feedback. Spec: [LA-5]. Implemented in Phase 1.
#pragma once
#include <deque>

#include "ofdm/core/types.hpp"

namespace ofdm {

/// The decision taken after frame f is applied to frame f + d. Frames f < d use QPSK.
class FeedbackChannel {
public:
    explicit FeedbackChannel(int delayFrames)
        : d_(delayFrames), q_(static_cast<std::size_t>(delayFrames), Modulation::QPSK) {}

    Modulation pushAndPop(Modulation decision) {
        if (d_ == 0) return decision;
        q_.push_back(decision);
        const Modulation out = q_.front();
        q_.pop_front();
        return out;
    }

private:
    int d_;
    std::deque<Modulation> q_;
};

}  // namespace ofdm
```

### 5.17 `include/ofdm/sim/metrics.hpp` (implemented in Phase 1, header-only)
```cpp
// Metric accumulation. Spec: [MET-1..3].
#pragma once
#include <cstdint>

#include "ofdm/core/types.hpp"

namespace ofdm {

struct FrameResult {
    std::int64_t bitErrors = 0, bits = 0;          // over complete packets (payload + CRC)
    std::int64_t packetErrors = 0, packets = 0;    // genie comparison
    std::int64_t crcFailures = 0;                  // consistency check
    std::int64_t goodPayloadBits = 0;
    Modulation modulation = Modulation::QPSK;
};

struct LinkMetrics {
    std::int64_t frames = 0, bitErrors = 0, bits = 0, packetErrors = 0, packets = 0, goodPayloadBits = 0;
    std::int64_t switches = 0;

    void add(const FrameResult& r) {
        ++frames;
        bitErrors += r.bitErrors;
        bits += r.bits;
        packetErrors += r.packetErrors;
        packets += r.packets;
        goodPayloadBits += r.goodPayloadBits;
    }
    double ber() const { return bits ? static_cast<double>(bitErrors) / static_cast<double>(bits) : 0.0; }
    double per() const { return packets ? static_cast<double>(packetErrors) / static_cast<double>(packets) : 0.0; }
    double goodputBps(double tFrameS) const {
        return frames ? static_cast<double>(goodPayloadBits) / (static_cast<double>(frames) * tFrameS) : 0.0;
    }
    double spectralEfficiency(double tFrameS, double occupiedBwHz) const { return goodputBps(tFrameS) / occupiedBwHz; }
};

}  // namespace ofdm
```

### 5.18 `include/ofdm/sim/link_simulator.hpp`
```cpp
// Orchestration through interfaces only (dependency injection). Constructor in Phase 1; runPoint in Phase 2 (WBS 2.7).
#pragma once
#include <array>
#include <cstdint>
#include <memory>

#include "ofdm/channel/ichannel.hpp"
#include "ofdm/core/config.hpp"
#include "ofdm/dsp/ifft_engine.hpp"
#include "ofdm/link/icqi_estimator.hpp"
#include "ofdm/link/ilink_adaptation_policy.hpp"
#include "ofdm/phy/imodulator.hpp"
#include "ofdm/phy/iofdm.hpp"
#include "ofdm/rx/ichannel_estimator.hpp"
#include "ofdm/rx/iequalizer.hpp"
#include "ofdm/rx/inoise_estimator.hpp"
#include "ofdm/sim/metrics.hpp"

namespace ofdm {

/// Every processing stage, owned by the simulator. Built by a factory from SimConfig (Phase 2).
struct Stages {
    std::array<std::unique_ptr<IModulator>, kNumModulations> modulators;   // index: modulationIndex()
    std::unique_ptr<IOfdmModulator> ofdmTx;
    std::unique_ptr<IOfdmDemodulator> ofdmRx;
    std::unique_ptr<IChannel> channel;
    std::unique_ptr<IChannelEstimator> estimator;
    std::unique_ptr<INoiseVarianceEstimator> noiseEstimator;
    std::unique_ptr<IEqualizer> equalizer;
    std::unique_ptr<ICqiEstimator> cqi;
    std::unique_ptr<ILinkAdaptationPolicy> policy;
};

struct PointResult {
    double snrDb = 0.0;
    LinkMetrics metrics;
    std::array<std::int64_t, kNumModulations> usage{};   // frames per modulation
};

class LinkSimulator {
public:
    /// Throws std::invalid_argument naming the first missing stage, or if cfg is null.
    LinkSimulator(ConfigPtr cfg, Stages stages);

    /// Runs one SNR point (spec Algorithm 1). Declared now, defined in Phase 2 (WBS 2.7).
    PointResult runPoint(double snrDb, std::uint64_t pointIndex);

    const SimConfig& config() const noexcept { return *cfg_; }

private:
    ConfigPtr cfg_;
    Stages stages_;
};

}  // namespace ofdm
```

> **Note:** `runPoint` is declared but **not defined** in Phase 1. Nothing may call it yet; doing so would be a link error, and that is intentional.

---

## 6. Implementation details for the Phase 1 components

### 6.1 `src/dsp/pocketfft_engine.cpp`
```cpp
#include <cmath>
#include <stdexcept>
#include <string>

#include "ofdm/dsp/pocketfft_engine.hpp"
#include "pocketfft_hdronly.h"

namespace ofdm {
namespace {

class PocketFftEngine final : public IFftEngine {
public:
    explicit PocketFftEngine(std::size_t n)
        : n_(n), shape_{n}, stride_{static_cast<std::ptrdiff_t>(sizeof(cf64))}, axes_{0},
          scale_(1.0 / std::sqrt(static_cast<double>(n))) {}

    std::size_t size() const noexcept override { return n_; }
    void forward(std::span<const cf64> in, std::span<cf64> out) const override { run(in, out, true); }
    void inverse(std::span<const cf64> in, std::span<cf64> out) const override { run(in, out, false); }

private:
    void run(std::span<const cf64> in, std::span<cf64> out, bool fwd) const {
        if (in.size() != n_ || out.size() != n_) throw std::invalid_argument("FFT size mismatch");
        // Strides are in BYTES. fct = 1/sqrt(N) in BOTH directions (unitary, C2).
        // PocketFFT caches plans internally, so repeated calls do not re-plan.
        pocketfft::c2c(shape_, stride_, stride_, axes_, fwd, in.data(), out.data(), scale_);
    }

    std::size_t n_;
    pocketfft::shape_t shape_;
    pocketfft::stride_t stride_;
    pocketfft::shape_t axes_;
    double scale_;
};

}  // namespace

std::unique_ptr<IFftEngine> makeFftEngine(std::size_t n, std::string_view backend) {
    if (n < 2) throw ConfigError("[DP1] FFT size must be >= 2");
    if (backend == "pocketfft") return std::make_unique<PocketFftEngine>(n);
    throw ConfigError("[DP1] unknown FFT back end '" + std::string(backend) + "'");
}

}  // namespace ofdm
```

### 6.2 `Rng`: inline in `rng.hpp`, or in `src/core/rng.cpp` (add it to the library if so)
```cpp
inline Rng::Rng(std::uint64_t baseSeed, std::uint64_t streamId) {
    std::seed_seq seq{static_cast<std::uint32_t>(baseSeed), static_cast<std::uint32_t>(baseSeed >> 32),
                      static_cast<std::uint32_t>(streamId), static_cast<std::uint32_t>(streamId >> 32)};
    eng_.seed(seq);
}
inline void Rng::bits(std::span<std::uint8_t> out) {
    for (auto& b : out) b = static_cast<std::uint8_t>(eng_() & 1u);
}
inline double Rng::normal() { return norm_(eng_); }
inline void Rng::addCawgn(std::span<cf64> x, double variance) {
    const double s = std::sqrt(variance / 2.0);
    for (auto& v : x) {
        const double re = norm_(eng_);   // two separate statements: evaluation order is defined
        const double im = norm_(eng_);
        v += cf64{s * re, s * im};
    }
}
```
> **Pitfall:** never write `cf64{s*norm_(eng_), s*norm_(eng_)}` and rely on argument order across compilers. Draw into named variables first so the stream is identical on GCC and Clang.

### 6.3 `src/phy/frame_layout.cpp`
- Logical indices: loop `l = −K/2 .. K/2`, skip `0`, append `l`. The bin is `((l % N) + N) % N`.
- Pilots: positions `0, D_f, 2D_f, … < K`. Data: all other positions, in ascending order. Null bins: all `b ∈ [0, N)` not active, in ascending order.
- `pn9(n)`: start `s = {1,1,1,1,1,1,1,1,1}`; while `s.size() < n + 9`, push `s[i+5] ^ s[i]` with `i = s.size() − 9`; return `s[9 .. 9+n)`.
- `pilotSequence(n)`: `c = pn9(2n)`; `p_j = ((1 − 2c[2j]) + j·(1 − 2c[2j+1])) / √2`.

### 6.4 `src/channel/pdp.cpp`
- Use the tables in §3.4. Merge co-located taps with `std::map<int, double>`; the map keeps delays ordered.
- `besselJ0(x)` must be **portable**: libc++ (macOS) does **not** provide `std::cyl_bessel_j`. Implement it with the midpoint rule on the integral representation, which is accurate to < 3e-15 for |x| ≤ 200:
  ```cpp
  double besselJ0(double x) {
      const int n = 32 + static_cast<int>(std::ceil(std::abs(x)));
      double acc = 0.0;
      for (int i = 0; i < n; ++i) {
          const double th = (i + 0.5) * std::numbers::pi / n;
          acc += std::cos(x * std::sin(th));
      }
      return acc / n;                       // J0(x) = (1/pi) * integral_0^pi cos(x sin th) d th
  }
  double rhoFromDoppler(double fd, double tf) { return besselJ0(2.0 * std::numbers::pi * fd * tf); }
  ```

### 6.5 `src/core/config.cpp`
- Parse with `nlohmann::json`, building a mutable local `SimConfig`. Call `validate()`, then return `std::make_shared<const SimConfig>(std::move(local))`.
- Write a `checkKeys(object, section, allowed)` helper and call it for the root and every section.
- Wrap `json::parse_error` / `json::type_error` / `std::ifstream` failure in `ConfigError`.
- `maxDelaySamples`: 0 for `awgn`; otherwise the PDP's `maxDelay()` at `F_s = N·Δf`.
- Implement `toJson` so that `configFromJson(toJson(*cfg))` round-trips exactly.

### 6.6 `src/core/workspace.cpp`
Size every buffer from the layout, using 6 bits/symbol (64-QAM) for the bit buffers. Allocate in the constructor only.

### 6.7 `src/sim/link_simulator.cpp`
Implement only the constructor. Check `cfg` and every pointer in `Stages`, including all three modulators. Throw `std::invalid_argument("LinkSimulator: missing stage '<name>'")` for the first null one.

### 6.8 `src/main.cpp` (CLI11)
```text
ofdm_sim --config <file.json> [--describe | --validate-only]
```
- `--config` is required and must name an existing file (`CLI::ExistingFile`). `--describe` and `--validate-only` are mutually exclusive (`excludes`). With neither flag, Phase 1 behaves like `--describe` and then prints `"(simulation engine: Phase 2, WBS 2.7)"`.
- Exit codes:
  - `0`: success or `--help`;
  - `1`: `ConfigError` (print `configuration error: <what>` to **stderr**);
  - `2`: command-line usage error.
- `--validate-only` prints `OK: <profile>` on success.
- `--describe` prints exactly the fields and formatting of §9.3.

---

## 7. `docs/assumptions.md` (write this content)

```markdown
# Assumptions and conventions (baseline: Design Freeze, Day 5)

Normative source: OFDM-AMC-SPEC-001. After Day 5, any change requires a row in the
Change Log below and an entry in the next weekly report.

## Conventions
- C2 Unitary DFT: forward and inverse both scaled by 1/sqrt(N). Parseval holds, and white noise
  has the same variance in time and frequency.
- C3 SNR = Es/N0 per data subcarrier; E|X|^2 = 1; sigma^2 = 10^(-SNR_dB/10) per time sample and
  per subcarrier. Time-domain SNR is (K/N)*Es/N0 because N-K bins are empty.
- C5 Complex noise CN(0, s2): real and imaginary parts each N(0, s2/2).
- C6 Bits MSB-first. C7 CRC-16/CCITT-FALSE (0x1021, init 0xFFFF, check 0x29B1).
- C9 Rounding half away from zero. C10 One RNG stream per (seed, SNR point) via std::seed_seq.

## Frame layout (default profile)
- N = 256, delta f = 15 kHz, F_s = 3.84 MHz, CP = 18 samples (4.69 us), 14 symbols/frame,
  T_frame = 14 * 274 / 3.84 MHz = 0.99896 ms.
- K = 200 active subcarriers (l = -100..-1, +1..+100), DC + 55 guard = 56 null bins.
- Comb pilots every 8th active subcarrier in every symbol: 25 pilots, 175 data subcarriers.
- Data resource elements per frame: 14 * 175 = 2450.
- Pilots: PN9 QPSK sequence, identical in every symbol and frame.

## Overhead
- eta = (175/200) * (256/274) = 0.8175 (pilots 12.5 %, CP 6.57 %).
- Packets: 1024 payload + 16 CRC = 1040 bits; packets/frame = floor(2450*log2(M)/1040) = 4 / 9 / 14.
- Peak goodput = packets * 1024 / T_frame = 4.100 / 9.226 / 14.351 Mb/s;
  peak SE over 3 MHz = 1.367 / 3.075 / 4.784 b/s/Hz.

## Modelling assumptions
A-01 Perfect time/frequency synchronisation. A-02 No RF impairments. A-03 Block fading within a
frame. A-04 AR(1) between frames, rho = J0(2 pi fD T_frame). A-05 Sample-spaced taps (rounded).
A-06 Each frame propagated from a zero state. A-07 Equal pilot/data power, one modulation per
frame. A-08 Uncoded, no HARQ. A-09 Error-free decision feedback, delay d frames. A-10 SISO.
A-11 Identical pilots every symbol. A-12 Error target PER <= 10 % (1040-bit packets), evaluated
on EPA. Uncoded links cannot meet it on EVA/ETU, which report an outage region instead.

## Change Log
| Day | Item | Change | Reason | Impact |
|---|---|---|---|---|
| 5 | - | Baseline | Design Freeze (DP2) | - |
```

---

## 8. Tests (all must pass in debug, release and asan)

**Tolerances are fixed. Do not relax them.**

### `tests/test_fft.cpp` (DP1)

| Test | Assertion |
|---|---|
| Round trip, N ∈ {64, 100, 256, 1024} (parameterised) | `max_n |IFFT(FFT(x)) − x| < 1e-12` for x ~ CN(0, 1) |
| Parseval, same sizes | `|ΣX² − Σx²| ≤ 1e-12 · Σx²` (relative) |
| Matches definition, N ∈ {64, 256} | for 8 values of k, `|X[k] − N^{-1/2} Σ x[n]e^{−j2πkn/N}| < 1e-10` (O(N²) reference) |
| Inverse matches definition, N = 64 | same check with `e^{+j…}` |
| In-place | `forward(x, x)` is bit-identical to `forward(x, y)` |
| Circular convolution theorem, N = 256 | for h = {1, 0.5j, −0.25+0.1j} and y = h ⊛ x (circular): `|Y[k] − H[k]·X[k]| < 1e-12`, where H is the **plain** DFT of h |
| Delta | `forward(δ[n])` = `1/√N` on every bin (within 1e-15) |
| Bad arguments | `makeFftEngine(1)` and `makeFftEngine(64, "nope")` throw `ConfigError`; a size mismatch throws `std::invalid_argument` |

### `tests/test_config.cpp` (DP2)

| Test | Assertion |
|---|---|
| Shipped configs valid | `loadConfig` on `default.json` and `demo.json` does not throw |
| Immutability | `static_assert(std::is_same_v<decltype(loadConfig({})), std::shared_ptr<const SimConfig>>)` |
| Round trip | `toJson(*configFromJson(toJson(*cfg))) == toJson(*cfg)` |
| Derived, default | values of §9.1 (doubles to 1e-12 relative; `T_frame` = 14·274/3.84e6) |
| Derived, demo | values of §9.2 |
| `snrPoints` | `[0, 30, 3]` → 11 points, last = 30.0 |
| One rejection per rule (parameterised; each mutates the default JSON) | `n_fft 8` → V1; `n_active_subcarriers 201` → V2; `256` → V2; `n_cp −1` → V3; `n_symbols_per_frame 0` → V4; `pilot_spacing 200` → V5; `subcarrier_spacing_hz 0` → V6; `payload_bits_per_packet 1001` → V7; `8000` → V8; `pdp "XYZ"` → V9; `pdp "ETU"` → V10; `pdp "EVA"` + `pilot_spacing 32` → V11; `equalizer "magic"` → V12; `target_per 1.5` → V13; `snr_db [10, 0, 1]` → V14 |
| Message contains rule ID | each case's `what()` contains `"[Vn]"` |
| Unknown key | `ofdm.n_cp_len` → message contains `unknown key 'ofdm.n_cp_len'` |
| Type error | `"n_fft": "256"` (a string) → `ConfigError` |
| Missing file / not JSON | `ConfigError` (`tests/data/not_json.json` contains `{ "profile": `) |
| `allow_isi` | `pdp "ETU"` + `allow_isi true` validates |

> **Pitfall (found by AddressSanitizer):** do not range-for over `loadJson().at("x").items()` on a temporary. Store the document in a local `const json g = …;` first.
> In parameterised tests, name the `INSTANTIATE_TEST_SUITE_P` name-generator parameter something other than `info` to avoid `-Wshadow`.

### `tests/test_rng.cpp`

| Test | Assertion |
|---|---|
| Complex noise | 4·10⁵ samples, var = 0.25: `E|w|²` within 1 %; each component 0.125 within 1.5 %; `|E[w²]| < 0.0025` |
| Determinism | same (seed, stream) → identical bits |
| Stream independence | streams 3 and 4 differ |
| **No collision** | `Rng(1, 1)` ≠ `Rng(2, 0)` (first 256 bits) |

### `tests/test_frame_layout.cpp`
Default: K = 200, 25 pilots, 175 data, 56 null, 2450 data RE, 3836 samples/frame. The sets are disjoint and complete, and DC is never active. Demo: 13 pilots, 39 data, 12 null. Golden values: §9.4.

### `tests/test_pdp.cpp`
Golden delays/powers (§9.5) to 1e-14; Σ P = 1 to 1e-14; `besselJ0` against reference values (§9.5) to 1e-13; `rhoFromDoppler` values to 1e-12.

### `tests/test_workspace.cpp`
For the default layout:
- every span has the size noted in §5.5 (`txBits` = 14700, `txTime` = 3836, `txGrid` = 3584, `channelEstimate` = 2800, `fftScratch` = 256);
- `data()` pointers are unchanged after a second call.

### `tests/test_interfaces.cpp`
- Includes **every** header in `include/ofdm/`.
- Defines minimal stub implementations of all ten interfaces and builds a `Stages`. `LinkSimulator` construction succeeds.
- Setting any one stage (including one modulator) to null throws `std::invalid_argument`.
- `FeedbackChannel(2)`: QAM64, QAM16, QPSK, QPSK pushed → QPSK, QPSK, QAM64, QAM16 returned. `FeedbackChannel(0)` passes decisions straight through.
- `LinkMetrics`: two frames of {bits 4160, bitErrors 4, packets 4, packetErrors 1, good 3072} → `per = 0.25`, `ber = 8/8320`, `goodput(1e-3) = 3.072e6`.
- `modulationIndex` round-trips with `modulationFromIndex`.

---

## 9. Reference values (golden)

### 9.1 Derived quantities, default profile
| Quantity | Value |
|---|---|
| F_s / T_s | 3.84 MHz / 260.4167 ns |
| T_u / T_cp / T_sym | 66.6667 / 4.6875 / 71.3542 µs |
| T_frame | 0.998958… ms (= 14·274/3.84e6 s) |
| n_pilot / n_data / n_null / data_re | 25 / 175 / 56 / 2450 |
| η | 0.8175182481751825 |
| d_max (EPA @ 3.84 MHz) | 2 |
| ρ (70 Hz) | 0.9523187909404301 |
| bits/frame (QPSK / 16 / 64) | 4900 / 9800 / 14700 |
| packets/frame | 4 / 9 / 14 |
| padding bits | 740 / 440 / 140 |
| peak goodput (Mb/s) | 4.100 / 9.226 / 14.351 |
| peak SE (b/s/Hz) | 1.367 / 3.075 / 4.784 |

### 9.2 Derived quantities, demo profile
F_s = 0.96 MHz; T_frame = 1.16667 ms; 13 / 39 / 12 / 546; η = 0.6; d_max (EXP 5 taps) = 4; ρ (70 Hz) = 0.9352505570608636; packets/frame 1 / 2 / 3; padding 52 / 104 / 156; peak goodput 0.878 / 1.755 / 2.633 Mb/s; peak SE 1.125 / 2.251 / 3.376.

### 9.3 Expected `ofdm_sim --config configs/default.json --describe` output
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

### 9.4 Frame layout and pilots (default profile)
- `activeBins[0..2] = 156, 157, 158`; `activeBins[98..101] = 254, 255, 1, 2`; `activeBins[197..199] = 98, 99, 100`.
- `logicalIndex[0] = −100`, `logicalIndex[99] = −1`, `logicalIndex[100] = +1`, `logicalIndex[199] = +100`.
- `pilotPositions = 0, 8, 16, …, 192` (25 entries). `dataPositions[0..8] = 1, 2, 3, 4, 5, 6, 7, 9, 10`.
- `nullBins` begins `0, 101, 102` and ends `153, 154, 155` (56 entries).
- `pn9(64) = 0000111101110000101100110110111101000011100110000100100010101110`. The period is 511, and the first 511 bits contain 256 ones.
- First 8 pilots × √2: `(1,1) (1,1) (−1,−1) (−1,−1) (1,−1) (−1,−1) (1,1) (1,1)`; every pilot has |c|² = 1 within 1e-15.

### 9.5 Power-delay profiles at F_s = 3.84 MHz (delays in samples; powers linear, normalised)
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
ρ = J0(2π·f_D·T_frame), with T_frame = 14·274/3.84e6:
- f_D = 5 Hz → 0.9997537888205759
- f_D = 70 Hz → 0.9523187909404301
- f_D = 300 Hz → 0.2917059672777706

Reference values of `besselJ0`: J0(0) = 1; J0(2.404825557695773) ≈ 0 (|value| < 1e-13); J0(1) = 0.7651976865579666; J0(10) = −0.2459357644513483.

The ETU profile has d_max = 19 > 18, so the default CP rejects it with V10. That is intended.

---

## 10. Supporting files

**`tests/data/bad_cp_etu.json`**: `{ "channel": { "pdp": "ETU" } }`
**`tests/data/unknown_key.json`**: `{ "ofdm": { "n_cp_len": 18 } }`
**`tests/data/not_json.json`**: `{ "profile": `

**`THIRD_PARTY.md`**: a table of the four packages in §2.2 (pin, licence, use, linked yes/no), plus one line stating that FFTW (GPL-2.0-or-later) is not used.

**`README.md`**: purpose; status "Phase 1 – Design Freeze"; build/test commands for the three presets; `ofdm_sim` usage; directory table; a one-paragraph conventions summary (C2, C3).

**`.github/workflows/ci.yml`**: on push and pull request, matrix {g++ release, g++ asan, clang++ release}. Steps: install `ninja-build`, configure with `-DOFDM_WARNINGS_AS_ERRORS=ON`, build, then `ctest --preset <preset>`.

**`scripts/check_all.sh`**: `set -euo pipefail`; for each preset in `debug release asan`, run `cmake --preset`, `cmake --build --preset`, `ctest --preset`; then print `ALL GREEN`.

**`.gitignore`**: `build/`, `results/`, `compile_commands.json`, `.vscode/`, `.idea/`, `__pycache__/`.

**`.clang-format`**: `BasedOnStyle: Google`, `IndentWidth: 4`, `ColumnLimit: 120`, `AccessModifierOffset: -4`.

---

## 11. Known environment pitfalls

| Symptom | Cause | Action |
|---|---|---|
| `std::cyl_bessel_j` not found (macOS / libc++) | libc++ lacks the C++17 special math functions | use `besselJ0` from §6.4 everywhere |
| Linker error `libclang_rt.asan…` with Clang + sanitizers | compiler-rt not installed | run the `asan` preset with GCC, or install compiler-rt; Clang still builds `release` |
| `-Wconversion` warnings at `size_t ↔ int` | index arithmetic | use explicit `static_cast<std::size_t>` at the use site; never disable the warning |
| Builds clean on GCC but fails on Clang with `-Wsign-conversion` | Clang's `-Wconversion` **includes** `-Wsign-conversion` (GCC's does not) | index containers with `std::size_t`, or cast explicitly; test the Clang build before declaring done |
| PocketFFT produces garbage | strides given in elements | strides are in **bytes** (`sizeof(cf64)`) |
| FetchContent fails for PocketFFT | the repository has no CMake project | populate the source only; create the `INTERFACE` target yourself (§2.2) |
| Different noise on GCC vs Clang | unspecified argument evaluation order | draw normals into named variables (§6.2) |

---

## 12. Definition of Done (DP1 and DP2 gate)

Run `scripts/check_all.sh` and confirm **all** of the following:

- [ ] `debug`, `release` and `asan` presets: configure, build with **0 warnings**, `ctest` 100 % passing.
- [ ] Clang `release` builds with 0 warnings (note: Clang's `-Wconversion` also checks sign conversions) and passes.
- [ ] **DP1:** every test in `test_fft.cpp` passes with the stated tolerances; `THIRD_PARTY.md` lists PocketFFT (BSD-3-Clause) with its commit; JSON is the configuration format.
- [ ] **DP2:** every header in §5 exists with the exact signatures; `test_interfaces.cpp` compiles all of them and constructs a `LinkSimulator` from stubs.
- [ ] `ofdm_sim --describe` output matches §9.3 exactly for the default configuration.
- [ ] Invalid configurations exit with code 1 and an `[Vn]` message; usage errors exit with 2.
- [ ] `docs/assumptions.md` contains §7.
- [ ] No Phase 2/3 algorithm is implemented; `LinkSimulator::runPoint` is declared only.

### Suggested commit sequence (Conventional Commits)
1. `build: CMake skeleton, presets, pinned dependencies`
2. `feat(core): types, conventions, deterministic Rng`
3. `feat(dsp): PocketFFT engine with unitary scaling (DP1)`
4. `feat(core): SimConfig schema, validation V1-V14, derived quantities`
5. `feat(phy): FrameLayout and PN9 pilots`
6. `feat(channel): 3GPP PDP tables and portable J0`
7. `feat: frozen interfaces, Workspace, LinkSimulator DI constructor`
8. `feat(cli): ofdm_sim --describe/--validate-only`
9. `test: unit and CLI tests for Phase 1`
10. `docs: assumptions, README, THIRD_PARTY; ci: GitHub Actions`

Then tag **`v0.1-plan`** (milestone M1 / Design Freeze).
