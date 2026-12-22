# 04 — Code Walkthrough: Header by Header and Source by Source

This chapter covers **all 20 headers** under `include/ofdm/**` and **all 7 sources** under `src/**` in dependency order (`core → dsp → phy → channel → rx/link → sim → main`). For each file: purpose, users/used-by, walkthrough (line-by-line for short files; structure then function-by-function for `config.cpp` and `main.cpp`), design rationale and alternatives, related tests, and a "Try it" command or tiny program.

> **Phase-boundary reminder:** anything marked *(declared only)* is only an interface declaration; there is no derived class in `src/` and tests exercise it only through local stubs.

---

# Part A — `core`

## A1. `include/ofdm/core/types.hpp` (54 lines)

**Purpose:** shared fundamental types and `ConfigError`; conventions C1 (zero-based indexing) and C6 (bits).
**Used by:** almost every header (`rng`, `config`, `workspace`, `ifft_engine`, `frame_layout`, `imodulator`, `iofdm`, `ichannel`, `icqi`, `ilink`, `metrics`, `feedback_channel`, `iequalizer`, ...). **Uses:** only the STL (`<complex>`, `<cstdint>`, `<stdexcept>`, `<string>`, `<vector>`).

Line-by-line:
- `:1` comment referencing C1/C6; `:2` `#pragma once`.
- `:11-14` aliases: `cf64`, `CVec`, `RVec`, `Bits` (one byte per bit, per C6).
- `:16-19` `enum class Modulation : int { QPSK=4, QAM16=16, QAM64=64 }` and `kNumModulations=3` (number of modulations for arrays).
- `:21` `order(m)` = constellation size $M$, `noexcept` because it is just a cast.
- `:23-30` `bitsPerSymbol`: QPSK→2, 16-QAM→4, 64-QAM→6. The trailing `return 0` handles the unreachable path after the `switch`.
- `:32-33` `modulationIndex` = `bitsPerSymbol/2 - 1` → 0,1,2; used to index `Stages::modulators` and `usage`.
- `:35-37` `modulationFromIndex` is the inverse (used to recover policy/statistics).
- `:39-46` `toString`: printable names for the CLI and messages.
- `:48-52` `ConfigError : std::runtime_error` inheriting constructors; the comment stresses it is thrown only at start-up.

**Why this way?** Why does the enum store explicit `M` values? Because `order(m)`, QAM power, and `qamEnergy` derive from it without a separate table. Why is `ConfigError` here rather than in `config.hpp`? Because even `pocketfft_engine.cpp:39-43` (invalid FFT size) throws it, and every module includes `types.hpp`. Alternative: a plain `enum`, which would mix freely with `int`.

**Tests:** `Interfaces.AllStubsConstruct` (`test_interfaces.cpp:119-128`), `Interfaces.ModulationIndexRoundTrip` (`:220-227`).
**Try it:** `ex14_enum.cpp` and `ex01_complex.cpp`.

---

## A2. `include/ofdm/core/conventions.hpp` (27 lines)

**Purpose:** constants and small convention helpers for C2/C3/C4/C7/C9 and `[SNR-1]`.
**Used by:** `src/core/config.cpp:14` and `tests/test_interfaces.cpp:16`. **Uses:** `<cmath>`, `<cstddef>`.

Line-by-line:
- `:6` `namespace ofdm::conv`.
- `:8-11` CRC-16/CCITT-FALSE constants: polynomial `0x1021`, initial value `0xFFFF`, check value `0x29B1` (the CRC of the string `"123456789"`); `Interfaces.AllStubsConstruct` checks `kCrcCheck`.
- `:13-14` `noiseVarianceFromSnrDb(snrDb) = 10^(-snrDb/10)`, implementing `[SNR-1]`.
- `:15-16` `dbToLin` and `linToDb` (dB/linear conversions, C8).
- `:18-19` `unitaryScale(n)=1/√n` (C2).
- `:21-22` `qamEnergy(M)=2(M-1)/3`: average power of an unnormalised square QAM constellation (C4). For QPSK ($M=4$) it gives 2; 16-QAM gives 10; 64-QAM gives 42.
- `:24-25` `roundHalfAway` = `std::lround` (C9).

**Why?** A header-only file with `inline` functions usable everywhere without link overhead and without needing C++20 modules. Alternative: `#define`, which is not type-safe. **Tests:** `test_interfaces.cpp:119-128`, `test_config.cpp:32-34` (relative tolerance 1e-12).

---

## A3. `include/ofdm/core/rng.hpp` (48 lines)

**Purpose:** deterministic random stream for each `(baseSeed, streamId)` (C5, C10).
**Used by:** `ichannel.hpp:5`, `tests/test_rng.cpp:11`, `test_interfaces.cpp:17`, `ex09_rng.cpp`. **Uses:** `<random>`, `<span>`, `<cmath>`, `<cstdint>`, `types.hpp`.

Walkthrough:
- `:13-25` class `Rng`: constructor, `bits(span)`, `normal()`, `addCawgn(span, variance)`, `engine()` (engine access for later phases), private members `std::mt19937_64 eng_` and `std::normal_distribution<double> norm_{0,1}`.
- `:27-31` constructor: `std::seed_seq` with four 32-bit words from `baseSeed` and `streamId`; `eng_.seed(seq)`. Why `inline` here? It is defined in a header and used in multiple translation units.
- `:33-35` `bits`: for each element `eng_() & 1u`; just the engine's least-significant bit (simple and fast; bit quality is checked indirectly by `test_rng`).
- `:37` `normal()`: returns one $\mathcal N(0,1)$ sample.
- `:39-46` `addCawgn`: `s=sqrt(variance/2)`, separate `re` and `im` draws from `norm_(eng_)` so ordering is deterministic, then `v += cf64{s*re, s*im}`. Result: each component variance is `variance/2` and total power is `variance` (C5).

**Why this way?** Streams are not built from `seed+index` so different sweeps cannot overlap (`02` section 12). Alternative: `std::default_random_engine`, whose implementation varies across libraries and would break determinism tests.

**Tests:** `Rng.ComplexNoiseStatistics` (`test_rng.cpp:16-43`) with a 400,000-sample statistical check; `Rng.Determinism` (`:52-56`); `Rng.StreamIndependence` (`:58-62`); `Rng.NoSeedPointCollision` (`:64-68`).
**Try it:** `ex09_rng.cpp`.

---

## A4. `include/ofdm/core/config.hpp` (102 lines)

**Purpose:** JSON schema represented as C++ structs, declarations of `loadConfig`/`configFromJson`/`toJson`/`validate`/`snrPoints`/`maxDelaySamples`/`derive`, plus `Derived` and `ConfigPtr`.
**Used by:** `frame_layout.hpp`, `workspace.hpp` (indirectly), `link_simulator.hpp`, `src/main.cpp`, `src/core/config.cpp`, config/interfaces/workspace tests, and examples `ex08`, `ex11`, `ex16`. **Uses:** `<nlohmann/json_fwd.hpp>` (forward declarations only, to keep the header light), `types.hpp`.

Sections:
- `:15-22` `OfdmParams` with default-profile defaults (`N=256, K=200, CP=18, Nsym=14, Df=8, Δf=15000`).
- `:24-28` `PacketParams`: `payloadBitsPerPacket=1024`, `kCrcBits=16`, `packetBits()=payload+16`.
- `:30-38` `ChannelParams`: `type` (`"tdl"`), `pdp` (`"EPA"`), `expTaps=5`, `expDecaySamples=1.0`, `dopplerHz=70`, `rho=-1` (negative means derive from Doppler), `allowIsi=false` (for negative tests).
- `:40-45` `ReceiverParams`: `estimator="ls_linear"`, `equalizer="zf"`, `noiseVariance="null_bins"`, `zfFloor=1e-12`.
- `:47-54` `LinkAdaptationParams`: `policy="threshold"`, `fixedModulation=QPSK`, `targetPer=0.10`, `marginDb=2`, `hysteresisDb=1`, `feedbackDelayFrames=1`.
- `:56-61` `SweepParams`: `snrDb{0,36,1}` start/stop/step triple, `minPacketErrors=100`, `minFrames=200`, `maxFrames=200000`.
- `:63-73` `SimConfig`: all sections plus `profile="default"`, `seed=20261215`, `outputDir="results/default"`.
- `:75-76` `using ConfigPtr = std::shared_ptr<const SimConfig>` — immutable.
- `:78-85` declarations: `loadConfig` and `configFromJson` (both throw `ConfigError`), `toJson`, `validate`, `snrPoints`, `maxDelaySamples`.
- `:87-100` `struct Derived` with `fsHz, tsS, tUsefulS, tCpS, tSymbolS, tFrameS, occupiedBwHz`, counts `nPilot/nData/nNull/dataRePerFrame`, `efficiency`, `rho`, `channelMaxDelay`, and `vector<PerMod>` where each `PerMod` has `m, bitsPerFrame, packetsPerFrame, paddingBits, peakGoodputBps, peakSe`; `:100` `Derived derive(const SimConfig&)`.

**Why `nlohmann/json_fwd.hpp`?** The header only needs the nlohmann type in declarations of `toJson`/`configFromJson`; including the full `json.hpp` would make everyone including `frame_layout.hpp`/`config.hpp` pay the compile cost. `config.cpp` includes `json.hpp` itself (`:11`). Alternative: hiding nlohmann behind a PIMPL layer, which adds complexity.

**Tests:** `Config.*` in `test_config.cpp`, `Interfaces.*` in `test_interfaces.cpp`.
**Try it:** `ex16_load_config.cpp` and `ex11_config_error.cpp`.

---

## A5. `src/core/config.cpp` (408 lines) — **structure, then function-by-function**

**Purpose:** implement `loadConfig`, `configFromJson`, `toJson`, `validate` (V1–V14), `snrPoints`, `maxDelaySamples`, and `derive`.
**Uses:** `config.hpp`, `nlohmann/json.hpp`, `pdp.hpp` (for `maxDelaySamples`), `conventions.hpp`.
**Used by:** `ofdm_core` (everything through `ofdm_sim`) and `unit_tests`.

### File structure

1. `:17-65` anonymous namespace: helpers `checkKeys`, `readOpt`, `sectionPtr`, `dataPositionsCount`, `parseFixedModulation`.
2. `:67-79` `loadConfig`.
3. `:81-167` `configFromJson`.
4. `:169-216` `toJson`.
5. `:218-342` `validate`.
6. `:344-358` `snrPoints`.
7. `:360-366` `maxDelaySamples`.
8. `:368-406` `derive`.

### 1. Helpers (`:17-65`)

- `checkKeys(obj, section, allowed)` (`:23-37`): iterates every object key; if it is not in `allowed`, builds `full = section.empty()? key : section+"."+key` and throws `ConfigError("unknown key '"+full+"'")`. **Why?** Catch typos such as `n_cp_len` that JSON parsing would otherwise ignore silently (CLI test `cli_reject_unknown_key`, `Config.UnknownKey`).
- `readOpt<T>(obj,key,out)` (`:39-42`): if the key exists, `out = obj.at(key).get<T>()`; if absent, the member's default is left untouched. **Why a template?** One version for `int`, `double`, `bool`, `std::string`, `std::vector<double>`.
- `sectionPtr(root,name)` (`:44-49`): returns `nullptr` if the section is absent; if present but not a JSON object, throws `ConfigError("section '...' must be a JSON object")`; otherwise returns a const pointer to the section. **Why a pointer?** Missing sections are checked simply with `if (const json* s = sectionPtr(...))` and absence means "all defaults".
- `dataPositionsCount(K,Df)` (`:51-54`): `K - ceil(K/Df)` — data count per symbol; used by V8.
- `parseFixedModulation(int)` (`:56-63`): converts the numeric JSON value to the enum; anything other than 4/16/64 throws `ConfigError("[V13] invalid fixed_modulation: ...")`. **Why?** JSON has only numbers; this helper rejects invalid values with a V13 tag.

### 2. `loadConfig` (`:67-79`)

`std::ifstream in(file)`; if it cannot open, `ConfigError("cannot open config file '...'")`. Then `in >> j` inside `try`; `json::parse_error` → "failed to parse config file", other `json::exception` → "failed to read config file". Finally `return configFromJson(j)`. **Why two catches?** A more precise message for syntax errors; both become `ConfigError` so the CLI returns exit code 1 (test `cli_reject_not_json`).

### 3. `configFromJson` (`:81-167`)

- `:84-86` root must be a JSON object; `checkKeys` on root keys: `profile, seed, ofdm, packet, channel, receiver, link_adaptation, sweep, output`.
- `:88-89` `profile`, `seed`.
- `:91-101` `ofdm` section with keys `n_fft, n_active_subcarriers, n_cp, n_symbols_per_frame, pilot_spacing, subcarrier_spacing_hz`.
- `:103-112` `packet`: `payload_bits_per_packet`, and if `crc` is present only `"crc16_ccitt"` is accepted, otherwise `[V7]`.
- `:114-124` `channel`: seven keys (`type, pdp, exp_taps, exp_decay_samples, doppler_hz, rho, allow_isi`).
- `:126-132` `receiver`: four keys.
- `:134-146` `link_adaptation`: six keys; `fixed_modulation` is read into a temporary `int` and converted with `parseFixedModulation` (`:139-141`). Note: the default `fixedModulation` is `Modulation::QPSK` (value 4).
- `:148-154` `sweep`: four keys.
- `:156-159` `output`: key `dir`.
- `:161` `validate(c)`; then `catch (const json::exception& e)` producing `"invalid configuration: ..."` (e.g. wrong type in `get<T>`); `:166` `return std::make_shared<const SimConfig>(std::move(c))`.
- **Why one big `try`?** Any nlohmann type error (e.g. `"256"` for `n_fft`) is converted to `ConfigError` at one point; test `Config.TypeError`.

### 4. `toJson` (`:169-216`)

The inverse of `configFromJson`: `profile`, `seed`, sections `ofdm`, `packet` (always `crc:"crc16_ccitt"`), `channel`, `receiver`, `link_adaptation` (`fixed_modulation` cast to `int`, `:202`), `sweep`, `output`. **Why?** JSON round-trip for `Config.RoundTrip`, saving final settings with results, and debugging. **Detail:** all keys are always written, even if absent in the input, because the defaults live in `SimConfig`. That is why `Config.RoundTrip` is stable.

### 5. `validate` (`:218-342`)

Each rule is marked with `// Vn`; the physical reasoning is in `02` section 13. Implementation notes:
- V1 `:222-224`: `nFft < 16`.
- V2 `:226-229`: odd `K`, range `[2, N-2]`.
- V3 `:231-234`: `nCp < 0 || nCp > N`.
- V4 `:236-238`: `nSymbolsPerFrame < 1`.
- V5 `:240-246`: `pilotSpacing < 1`, then `ceil(K/Df) < 2` (using `double` to avoid integer division).
- V6 `:248-250`: `!(subcarrierSpacingHz > 0.0)` — deliberately written `!(x > 0)` to catch `NaN` (since `NaN > 0` is false).
- V7 `:252-255`: `payloadBitsPerPacket <= 0 || % 8 != 0`.
- V8 `:257-263`: `availableBits = 2LL * Nsym * nData` (QPSK bits in the frame) must be ≥ `payload + 16`; uses `long long` to avoid overflow.
- V9 `:265-282`: channel type (`awgn|tdl`), `pdp` (`EPA|EVA|ETU|EXP`), `expTaps≥1`, `expDecaySamples>0`, `dopplerHz≥0`, `rho≤1`.
- V10 `:284-289`: `fsHz = N*Δf`, `dMax = maxDelaySamples(...)`; if `!allowIsi && nCp < dMax` → `[V10] ... N_CP = 18 < L - 1 = 19`.
- V11 `:291-294`: if `estimator != "perfect"` and `Df*(dMax+1) > N` → `[V11]`.
- V12 `:296-309`: estimator/equalizer/noise names and `zfFloor>0`.
- V13 `:311-325`: `policy` (`fixed|threshold`), `0<targetPer<1`, `hysteresisDb≥0`, `std::isfinite(marginDb)`, `feedbackDelayFrames` in `[0,10]`.
- V14 `:327-341`: `snrDb.size()==3`, `step>0`, `stop≥start`, `minPacketErrors≥1`, `minFrames≥1`, `maxFrames≥minFrames`.

**Why `!(x > 0)` instead of `x <= 0`?** Because with `NaN`, `NaN > 0` is false, so `!(NaN>0)` is true and NaN is rejected too.

### 6. `snrPoints` (`:344-358`)

If the vector is not a triple, or `step<=0`, or `stop<start`, returns an empty vector. Otherwise point count is `floor((stop-start)/step + 1e-9) + 1` and point `i` is `start + i*step`. For demo (`[0,30,3]`): 11 points 0,3,...,30 (test `Config.SnrPoints`). **Why `1e-9`?** To absorb floating-point error such as `(10.0-0.0)/0.1 = 99.99999999999999`, which would otherwise lose a point. **Why multiply `i*step` instead of repeated addition?** To avoid accumulated rounding error.

### 7. `maxDelaySamples` (`:360-366`)

Zero for `awgn`; for `tdl` with `EXP`, `maxDelay()` of `exponentialPdp` (which equals `nTaps-1`); otherwise `samplePdp3gpp(pdp, fsHz).maxDelay()`. Invalid type → `ConfigError [V9]`. **Why?** A single source of truth for V10, V11, and `Derived::channelMaxDelay`, so all see the same number.

### 8. `derive` (`:368-406`)

- `:372-378` times: `fsHz = N*Δf`, `tsS=1/fsHz`, `tUsefulS=N*tsS`, `tCpS=nCp*tsS`, `tSymbolS=(N+nCp)*tsS`, `tFrameS=nSym*tSymbolS`, `occupiedBwHz=K*Δf`.
- `:380-386` counts: `nPilot=ceil(K/Df)`, `nData=K-nPilot`, `nNull=N-K`, `dataRePerFrame=nSym*nData`, `efficiency=(nData/K)*(N/(N+CP))` — computed in `double` so integer division does not lose precision.
- `:388-389` `rho`: use `channel.rho` if ≥ 0, otherwise `rhoFromDoppler(dopplerHz, tFrameS)`; `channelMaxDelay = maxDelaySamples(...)`.
- `:391-403` loop over the three modulations: `bitsPerFrame = dataRePerFrame*bitsPerSymbol(m)`, `packetsPerFrame = bitsPerFrame / packetBits` (integer division = floor), `paddingBits = bitsPerFrame - packetBits*packetsPerFrame`, `peakGoodputBps = packetsPerFrame*payload/T_frame`, `peakSe = goodput/occupiedBwHz`.
- **Why keep `Derived` separate from `SimConfig`?** User inputs and derived values should not mix; `toJson` saves only `SimConfig`, and `derive` always recomputes from scratch (tests compare against golden numbers).

**Tests:** `tests/test_config.cpp` (all 10 regular tests + 15 parameterised tests); CLI output in `07`.
**Try it:** `ex08_derived.cpp` and `./build/release/ofdm_sim --config configs/default.json --describe`.

---

## A6. `include/ofdm/core/workspace.hpp` (40 lines) and `src/core/workspace.cpp` (29 lines)

**Purpose:** pre-allocated buffers for one frame; zero allocation in the hot loop.
**Used by:** no Phase 1 source includes it (Phase 2 will); only `tests/test_workspace.cpp`, `tests/test_interfaces.cpp` (includes the header at `:19` for compile coverage), and `ex15_workspace.cpp`. **Uses:** `<span>`, `<vector>`, `<cstdint>`, `types.hpp`, `frame_layout.hpp`.

Header:
- `:12-13` comment: one `Workspace` per frame; sized for the largest constellation (6 bits per RE); one instance per thread/SNR.
- `:16` `explicit Workspace(const FrameLayout&)`.
- `:17-20` copying forbidden (`= delete`), default move and `noexcept`.
- `:22-32` eleven `std::span` getters: `txBits`, `rxBits` (both `dataRePerFrame*6`), `dataSymbols` (`dataRePerFrame`), `txGrid`, `rxGrid` (`nSym*nFft`), `txTime`, `rxTime` (`samplesPerFrame`), `channelEstimate` (`nSym*nActive`), `equalized` (`dataRePerFrame`), `postSnr` (`dataRePerFrame`), `fftScratch` (`nFft`). All non-const and `noexcept`.
- `:34-37` private members: two `Bits`, eight `CVec`, one `RVec`.

Source (`:8-27`):
```cpp
Workspace::Workspace(const FrameLayout& layout) {
    const auto dataRe = static_cast<std::size_t>(layout.dataRePerFrame());
    const auto grid = static_cast<std::size_t>(layout.nSymbols()) * static_cast<std::size_t>(layout.nFft());
    const auto time = static_cast<std::size_t>(layout.samplesPerFrame());
    const auto hEst = static_cast<std::size_t>(layout.nSymbols()) * static_cast<std::size_t>(layout.nActive());
    const auto nFft = static_cast<std::size_t>(layout.nFft());
    txBits_.assign(dataRe * 6, 0);
    ...
```
Every vector gets its size and initial value via `assign`. `dataRe * 6`: up to 6 bits for 64-QAM; QPSK/16-QAM leave unused space but never run short (fixed buffer for all modulations). **Why `assign` rather than `resize`?** `assign` states the intent "fill with a value" explicitly.
**Real sizes (default):** `txBits/rxBits=14700`, `dataSymbols=2450`, `txGrid/rxGrid=3584` (256×14), `txTime/rxTime=3836` (274×14), `channelEstimate=2800` (14×200), `equalized=2450`, `postSnr=2450`, `fftScratch=256` (`test_workspace.cpp:11-26`, `ex15_workspace.cpp`).
**Why move-only?** To prevent accidental copying of tens of kilobytes, and moving keeps buffers in place (test `PointersAreStable` `:28-55`).
**Tests:** `Workspace.DefaultLayoutSizes`, `Workspace.PointersAreStable`. **Try it:** `ex15_workspace.cpp` (real output: `after move size = 3584, pointer kept = yes`).

---

# Part B — `dsp`

## B1. `include/ofdm/dsp/ifft_engine.hpp` (21 lines) — frozen interface

**Purpose:** `IFftEngine` interface for the unitary DFT (C2, [DFT-1], DP1). **Used by:** `pocketfft_engine.hpp`, `link_simulator.hpp`, `tests/test_interfaces.cpp`.
- `:10-12` comment with the exact forward/inverse formula with factor $N^{-1/2}$ and the contract "both buffers must have length `size()`, otherwise `std::invalid_argument`; in-place is allowed".
- `:13-19` class: virtual destructor `= default`, pure `size()` `noexcept`, `forward(span<const cf64>, span<cf64>) const = 0`, `inverse(...) const = 0`. Note the `const` on the transforms: the engine does not change logical state (PocketFFT's internal plan cache is an implementation detail; the API is const). **Why an interface?** DP1 picked PocketFFT, but another backend (FFTW, ruled out by GPL, or a teaching implementation) can be added later without changing consumers (Dependency Inversion).
**Test:** its stub is in `test_interfaces.cpp:39-44` (`StubFft`) for constructing `Stages`; the real engine is tested in `test_fft.cpp`.

## B2. `include/ofdm/dsp/pocketfft_engine.hpp` (14 lines) and `src/dsp/pocketfft_engine.cpp` (45 lines)

**Purpose:** factory `makeFftEngine(n, backend="pocketfft")` (DP1). **Uses:** `ifft_engine.hpp`; the source includes `pocketfft_hdronly.h` (PocketFFT header-only, included as `SYSTEM`).
Header `:11-12`: "Throws ConfigError if n < 2 or the back end is unknown."
Source `:12-35` class `PocketFftEngine final : public IFftEngine`:
  - `:14-16` constructor: `n_`, `shape_{n}`, `stride_{sizeof(cf64)}`, `axes_{0}`, `scale_=1/sqrt(n)`.
  - `:18-20` overrides: `size()`, `forward → run(in,out,true)`, `inverse → run(in,out,false)`.
  - `:23-28` `run`: checks lengths (`in.size() != n_ || out.size() != n_` → `std::invalid_argument("FFT size mismatch")`); comment "Strides are in BYTES. fct = 1/sqrt(N) in BOTH directions (unitary, C2). PocketFFT caches plans internally, so repeated calls do not re-plan."; calls `pocketfft::c2c(shape_, stride_, stride_, axes_, fwd, in.data(), out.data(), scale_)`.
  - `:39-43` factory: `n<2` → `ConfigError("[DP1] FFT size must be >= 2")`; `backend=="pocketfft"` → `std::make_unique<PocketFftEngine>(n)`; otherwise `ConfigError("[DP1] unknown FFT back end '...'")`.

**Why `final`?** Prevents accidental inheritance from the backend; a new backend implements `IFftEngine` instead.
**Why is the class in an anonymous namespace?** Only `makeFftEngine` is public API; users should not know the concrete `PocketFftEngine` type.
**In-place:** `in` and `out` may alias the same memory; test `Fft.InPlaceIsBitIdentical` proves in-place output is bit-identical to out-of-place.
**Tests:** six `Fft.*` tests (`ForwardMatchesDefinition`, `InverseMatchesDefinition`, `InPlaceIsBitIdentical`, `CircularConvolutionTheorem`, `DeltaTransformsToConstant`, `BadArguments`) and parameterised `Sizes/FftSizes.RoundTrip/*` and `Sizes/FftSizes.Parseval/*` for $N\in\{64,100,256,1024\}$. A scaling bug in `H` was previously caught by `CircularConvolutionTheorem` (`02` section 3).
**Try it:** `ex04_fft8.cpp` (real output: eight lines `(0.353553,0.000000)`, `1/sqrt(8) = 0.353553`, `round-trip max error = 0.000000`).

---

# Part C — `phy`

## C1. `include/ofdm/phy/frame_layout.hpp` (40 lines) and `src/phy/frame_layout.cpp` (70 lines)

**Purpose:** resource grid `[GRID-1..3]` and PN9 pilots `[PN-1..2]` (complete in Phase 1).
**Used by:** `workspace.hpp:8`, `test_frame_layout.cpp`, `test_workspace.cpp`, `ex05`, `ex07`. **Uses:** `config.hpp` (for `OfdmParams`), `types.hpp`, `<vector>`.

Header:
- `:12` `explicit FrameLayout(const OfdmParams&)`.
- `:14-17` sizes: `nFft()`, `nActive()` (from `activeBins_.size()`), `nSymbols()`, `cpLen()`.
- `:19-24` vectors: `logicalIndex` ($\ell_a$), `activeBins` ($b_a$), `pilotPositions` ($P$), `dataPositions` ($D$), `nullBins`, `pilotSymbols` ($c_j$).
- `:26-29` derived quantities: `dataRePerSymbol = |D|`, `dataRePerFrame = nSym*|D|`, `samplesPerSymbol = N+N_CP`, `samplesPerFrame = nSym*(N+N_CP)`.
- `:31-34` private members: `nFft_, nSym_, nCp_` and five `int` vectors + `CVec pilots_`.
- `:37-38` free functions: `Bits pn9(int)`, `CVec pilotSequence(int)`.

Source:
- `:10-21` constructor, logical indices/bins: `half = K/2`; loop `l` from `-half` to `half`, skip `l==0` (DC never active [GRID-1]); `logical_.push_back(l)`; `activeBins_.push_back(((l % nFft_) + nFft_) % nFft_)` — double modulo makes a negative remainder positive in C++ (`(-100)%256==-100`). Default: `logical[0]=-100→bin 156`, `logical[199]=100→bin 100`.
- `:23-28` pilots `[GRID-2]`: `for (a=0; a<K; a+=Df) pilotPos_.push_back(a)` (0,8,...,192); then `for (a=0; a<K; ++a) if (a%Df != 0) dataPos_.push_back(a)` (the rest).
- `:30-35` `nullBins`: `vector<bool> active(N,false)`, mark `activeBins_`, then collect every inactive `b` (including 0=DC and 101..155).
- `:37` `pilots_ = pilotSequence(static_cast<int>(pilotPos_.size()))`.
- `:40-53` `pn9(nBits)`: `vector<int> s(9,1)` initial state of nine ones; loop until `s.size() >= nBits+9`: `i = s.size()-9`, `s.push_back(s[i+5]^s[i])` (formula [PN-1]); output `s[n+9]` as `uint8_t`. **Why is `s` `int`?** XOR on `uint8_t`/`vector<bool>` promotes to `int`; being explicit is cleaner. **Why this length?** For $n$ output bits we need $s[0..n+8]$.
- `:55-68` `pilotSequence(nPilots)`: `c = pn9(2*nPilots)`; for each `j`, `re = 1 - 2*c[2j]`, `im = 1 - 2*c[2j+1]`, and `out.emplace_back(re/√2, im/√2)` ([PN-2]).

**Why this way?** `FrameLayout` is constructed from `OfdmParams`, not `SimConfig`, so it is a self-contained unit testable with arbitrary parameters (test `DemoCounts` with `demoParams()`, which changes only `OfdmParams`). Why are `pilotPositions` and `dataPositions` indexed by position $a$ (0..K−1) rather than bin $b$? Because data ordering across all modules uses active positions, while `logicalIndex`/`activeBins` provide the mapping to $\ell$ and $b$. Alternative: a struct per RE would use more memory and hurt cache behaviour.
**Real numbers (`ex05_bins.cpp`):** 25/175/56; first bins 156..160, last 96..100; first pilots 0,8,16,24,32; first null bins 0,101,102,103,104; PN9(64) matches the test; 511 bits with 256 ones.
**Tests:** `FrameLayout.DefaultCounts`, `DefaultSetsAreDisjointAndComplete`, `DefaultGoldenValues`, `DemoCounts`, `Pn9.GoldenSequence`, `Pn9.PeriodAndWeight`, `Pilots.GoldenFirstEight` (`test_frame_layout.cpp:36-146`).
**Try it:** `ex05_bins.cpp`, `ex07_pn9.cpp`.

## C2. `include/ofdm/phy/imodulator.hpp` (21 lines) — *(declared only)*

**Purpose:** square Gray QAM modulator interface `[MAP-1]`, `[MAP-2]`; Phase 2 implementation (WBS 2.2).
- `:12` virtual destructor; `:13` pure `modulation()` `const noexcept`; `:14` `bitsPerSymbol()` calling the free function `ofdm::bitsPerSymbol` (in `types.hpp`) — a non-virtual shared helper.
- `:15-18` `map(bits, syms)` with contract `bits.size() == syms.size()*bitsPerSymbol()` and unit average energy; `demapHard(syms, bits)` hard decision with minimum distance and independent I/Q slicing.
**Why this shape?** `map`/`demapHard` use `span` so any `Workspace` buffer connects without copies; `bitsPerSymbol` lives in the base so derived classes do not repeat it. **Phase 1 test:** only `StubModulator` in `test_interfaces.cpp:46-55` for constructing `LinkSimulator`/`Stages`. No real implementation exists.

## C3. `include/ofdm/phy/iofdm.hpp` (25 lines) — *(declared only)*

**Purpose:** `IOfdmModulator` and `IOfdmDemodulator` interfaces `[GRID-3]`, `[OFDM-1..3]`; Phase 2 (WBS 2.3-2.4).
- `:9-16` `IOfdmModulator`: `buildGrid(dataSyms, grid)` (data in data-RE order + pilots → grid `[nSym][nFft]`, zeros on null bins); `modulate(grid, timeSignal)` (unitary IFFT per symbol, prepend CP, serialise → `nSym*(nFft+nCp)` samples).
- `:18-23` `IOfdmDemodulator`: `demodulate(timeSignal, grid)` (drop first `nCp` samples of each symbol, unitary FFT → grid).
**Why separate?** Modulator and demodulator can be tested independently; separating `buildGrid` from `modulate` lets grid/pilot tests check the grid before IFFT. `test_interfaces.cpp:57-66` provides stubs for both. **Declared only.**

---

# Part D — `channel`

## D1. `include/ofdm/channel/pdp.hpp` (20 lines) and `src/channel/pdp.cpp` (102 lines)

**Purpose:** compute 3GPP and EXP PDP tables, portable `besselJ0`, and `rhoFromDoppler` (`[CH-1]`, `[CH-2]`).
**Used by:** `config.cpp:13` (for `maxDelaySamples`), `test_pdp.cpp`, `test_interfaces.cpp:14`, `ex06_pdp.cpp`. **Uses:** `<cmath>`, `<map>`, `<numbers>`, `<stdexcept>`, `<string>`, `<vector>`.

Header:
- `:9-13` `struct PowerDelayProfile { vector<int> delays; vector<double> powers; int maxDelay() const { return delays.empty()?0:delays.back(); } };` — `delays` ascending and `powers` normalised.
- `:15-18` declarations: `samplePdp3gpp(name, fsHz)`, `exponentialPdp(nTaps, decaySamples)`, `besselJ0(x)`, `rhoFromDoppler(dopplerHz, tFrameS)`.

Source:
- `:15-34` `ProfileEntry` (name, delays in ns, powers in dB) in an anonymous namespace, and `profileTable()` building tables `EPA` (7 taps), `EVA` (9 taps), `ETU` (9 taps) **once** as `static const`. Values match the 3GPP tables exactly. Local `static` means constructed only once (thread-safe initialisation since C++11).
- `:38-46` `samplePdp3gpp`: linear search of the name in the table; not found → `std::invalid_argument("unknown 3GPP PDP '...'")` (a programming error, since `validate` already checked the name).
- `:48-54` merge: for each tap `tauS = delaysNs[i]*1e-9`, `d = static_cast<int>(std::lround(tauS*fsHz))`, `merged[d] += pow(10, powersDb[i]/10)`. **Why `std::map`?** Sorted and self-merging (`03` section 21).
- `:56-60` sum all powers.
- `:62-68` construct `PowerDelayProfile` with `reserve(merged.size())`, fill `delays` and `powers/total` (normalisation).
- `:72-84` `exponentialPdp(nTaps, decaySamples)`: empty if `nTaps<1`; `power = exp(-l/decaySamples)` for `l=0..nTaps-1`, sum and divide all by the sum. Note: `delays` = 0..nTaps-1.
- `:86-96` `besselJ0(x)`: `n = 32 + ceil(|x|)`; midpoint loop `th = (i+0.5)*pi/n`, `acc += cos(x*sin(th))`, `return acc/n`. Derivation and accuracy in `02` section 10. **Why `std::numbers::pi`?** Standard C++20 constant with full precision; replaces non-standard `M_PI`.
- `:98-100` `rhoFromDoppler`: `besselJ0(2*pi*dopplerHz*tFrameS)`.

**Why this way?** `samplePdp3gpp` takes the name as `std::string` (convenient for JSON and messages). With `allow_isi=true` and ETU, `maxDelaySamples` returns 19 and `validate` passes V10. Alternative for J0: `std::cyl_bessel_j`, which is missing/inconsistent on some toolchains.
**Tests:** `Pdp.EpaGolden`, `Pdp.EvaGolden`, `Pdp.EtuGolden`, `Pdp.ExponentialGolden`, `Bessel.ReferenceValues`, `Bessel.DopplerCorrelation` (`test_pdp.cpp:29-74`).
**Try it:** `ex06_pdp.cpp` (real output: EPA `0.991205…, 0.006122…, 0.002672…`; `rho(5)=0.999754`, `rho(70)=0.952319`, `rho(300)=0.291706`) and `ex11_config_error.cpp` (ETU: `N_CP = 18 < L - 1 = 19`).

## D2. `include/ofdm/channel/ichannel.hpp` (22 lines) — *(declared only)*

**Purpose:** `IChannel` interface (`[CH-3..5]`); Phase 2 implementation (WBS 2.5-2.6).
- `:13-14` `advanceFrame(Rng&)` — one-frame AR(1) evolution of taps (no-op for AWGN); takes `Rng&` because each stream is independent.
- `:15-16` `apply(x, y) const` — `y[n] = Σ_l h_l x[n-l]` with zero initial state per frame; noise is added separately (in `LinkSimulator` via `Rng::addCawgn`).
- `:17-18` `frequencyResponse(H) const` — **plain** DFT of the taps (not unitary!), consistent with the theorem in `02` section 3.
- `:19` `maxDelay() const noexcept`.
**Why is `apply` const but `advanceFrame` non-const?** Applying the channel for one frame does not change state; evolving the channel between frames does. **Test:** stub in `test_interfaces.cpp:68-74`; **no real implementation exists.**

---

# Part E — `rx` and `link`

## E1. Three receiver interfaces — all *(declared only)*

### `include/ofdm/rx/ichannel_estimator.hpp` (17 lines)
`:13-14` `estimate(rxGrid, hEst)` — `rxGrid [nSym][nFft]` → estimates on active positions `[nSym][nActive]`; `[EST-1..3]`, Phase 3 (WBS 3.1-3.2). The comment warns that linear interpolation is over the **logical index $\ell$**, not position $a$ (spacing in $\ell$ is uniform, whereas bins $b$ jump by 2 around DC). Stub: `test_interfaces.cpp:76-79`.

### `include/ofdm/rx/iequalizer.hpp` (17 lines)
`:12-14` `equalize(Y, H, noiseVar, xHat, postSnr) const` — `Y`, `H` in data-RE order; outputs `xHat` and `gamma_k = |H|^2/noiseVar`; `[EQ-1..4]`, Phase 3 (WBS 3.3). **Why is `postSnr` separate from `xHat`?** CQI and the adaptation policy need post-equalisation SNR, not just hard symbols. Stub: `test_interfaces.cpp:86-90`.

### `include/ofdm/rx/inoise_estimator.hpp` (16 lines)
`:12-13` `estimate(rxGrid) const` — mean $|Y|^2$ over null bins across all symbols (or the true $\sigma^2$ in genie mode); `[NV-1]`, Phase 3. **Why null bins?** Those bins carry no signal, only noise (and a zero channel), so their average power estimates noise. Stub: `test_interfaces.cpp:81-84`.

## E2. `include/ofdm/link/feedback_channel.hpp` (28 lines) — implemented in Phase 1

**Purpose:** delayed, error-free feedback channel `[LA-5]`.
**Used by:** `tests/test_interfaces.cpp:22` (the only includer in Phase 1). **Uses:** `<deque>`, `types.hpp`.

Line-by-line:
- `:10` class `FeedbackChannel`.
- `:12-13` constructor `explicit FeedbackChannel(int delayFrames)` initialising `d_(delayFrames)` and queue `q_` with `delayFrames` entries of `Modulation::QPSK`: frames `f < d` must use QPSK (the policy has not decided yet).
- `:15-21` `pushAndPop(decision)`: if `d_==0`, return the incoming decision immediately (no delay); otherwise push the new decision to the back of the queue, read `front()`, then `pop_front()`. Since `q_` starts full of QPSK, early outputs are QPSK; after `d` calls the real decisions emerge.
- **Why `std::deque` rather than `std::queue`?** `std::queue` has `front/pop` but `pop` returns nothing; using `deque` directly lets code read `front` before `pop` and stay short. **Why initial QPSK?** It is the most robust modulation (lowest SNR requirement) as the safe starting decision.

**Tests:** `Interfaces.FeedbackChannelDelayTwo` (`delay=2`: outputs `QPSK, QPSK, QAM64, QAM16`) and `Interfaces.FeedbackChannelDelayZero` (`delay=0`: inputs come back immediately) in `test_interfaces.cpp:189-202`. **Try it:** run those two tests: `ctest --preset release -R FeedbackChannel`.

## E3. Two other link interfaces — *(declared only)*

### `include/ofdm/link/icqi_estimator.hpp` (16 lines)
`:12-13` `effectiveSnrDb(postSnr, m) const` — the "effective CQI":

$$\gamma_{\text{eff},M} = f_M^{-1}\!\Big(\frac{1}{K_d}\sum_k f_M(\gamma_k)\Big)$$

where $f_M$ is the exact AWGN BER curve for Gray QAM of size $M$. In words: average the subcarrier BERs, then invert to find the single SNR that gives the same BER. `[LA-3]`, Phase 3 (WBS 3.5). Stub: `test_interfaces.cpp:92-95`.

### `include/ofdm/link/ilink_adaptation_policy.hpp` (16 lines)
`:12-13` `reset()` (return state to QPSK) and `select(postSnr)` (once per frame, choose the modulation); `[LA-4]`, Phase 3 (WBS 3.5). Stub: `test_interfaces.cpp:97-101`. **Why `reset`?** Each SNR point/stream must start from a known QPSK state so results do not leak between sweeps.

---

# Part F — `sim`

## F1. `include/ofdm/sim/metrics.hpp` (37 lines)

**Purpose:** accumulate metrics `[MET-1..3]`; complete and header-only/inline (no source file).
**Used by:** `link_simulator.hpp:17`, `test_interfaces.cpp`.
- `:9-15` `FrameResult`: `bitErrors, bits` (complete packets only: payload+CRC), `packetErrors, packets` (compared against genie), `crcFailures` (consistency check), `goodPayloadBits`, `modulation`.
- `:17-35` `LinkMetrics`: counters `frames, bitErrors, bits, packetErrors, packets, goodPayloadBits, switches`; `add(r)` does `++frames` and sums everything except `crcFailures`/`modulation`/`switches`; `ber()`, `per()` (guarded against divide-by-zero), `goodputBps(tFrameS)` = `goodPayloadBits/(frames*tFrameS)`, `spectralEfficiency` = goodput/`occupiedBwHz`.
- **Why does `add` add only some fields?** `crcFailures` is a diagnostic counter and `switches` is managed separately; `modulation` is counted in `usage`.
- **Why `std::int64_t`?** Up to `maxFrames=200000` with thousands of bits per frame → bit counts may overflow `int32`; 64-bit is safe.
**Test:** `Interfaces.LinkMetricsAccumulation` (`test_interfaces.cpp:204-218`): two frames with `bits=4160, bitErrors=4, packets=4, packetErrors=1, goodPayloadBits=3072` → `per=0.25`, `ber=8/8320`, `goodputBps(1e-3)=3.072e6`.

## F2. `include/ofdm/sim/link_simulator.hpp` (55 lines) and `src/sim/link_simulator.cpp` (36 lines)

**Purpose:** simulation orchestrator through interfaces (dependency injection). Constructor complete in Phase 1; `runPoint` declared for Phase 2 (WBS 2.7).
**Used by:** `link_simulator.cpp`, `test_interfaces.cpp:31`. **Uses:** ten interface headers (`ichannel`, `ifft_engine`, `icqi`, `ilink`, `imodulator`, `iofdm`, `ichannel_estimator`, `iequalizer`, `inoise_estimator`, `metrics`) plus `config.hpp`.

Header:
- `:22-32` `struct Stages`: `std::array<std::unique_ptr<IModulator>, kNumModulations> modulators` (indexed by `modulationIndex()`), then eight `unique_ptr`s: `ofdmTx`, `ofdmRx`, `channel`, `estimator`, `noiseEstimator`, `equalizer`, `cqi`, `policy`.
- `:34-38` `struct PointResult { double snrDb; LinkMetrics metrics; std::array<int64_t,kNumModulations> usage{}; }`.
- `:40-53` class `LinkSimulator`: constructor `LinkSimulator(ConfigPtr cfg, Stages stages)` that "throws `std::invalid_argument` naming the first missing stage if cfg is null or any stage is missing"; `PointResult runPoint(double snrDb, std::uint64_t pointIndex)` (declaration only; defined in Phase 2); `config()` const; private members `ConfigPtr cfg_`, `Stages stages_`.

Source:
- `:11-14` `template <typename T> void requireStage(const T& stage, const char* name)`: if `!stage` → `std::invalid_argument("LinkSimulator: missing stage '"+name+"'")`.
- `:18-20` constructor: moves members; `if (!cfg_)` → message `missing stage 'config'`.
- `:21-24` loop `i=0..kNumModulations-1`: null `stages_.modulators[i]` → `missing stage 'modulator[i]'` (name includes index).
- `:26-33` eight `requireStage` calls with names `ofdmTx, ofdmRx, channel, estimator, noiseEstimator, equalizer, cqi, policy` in that order.

**Why a separate `Stages`?** A constructor with ten separate arguments is ugly and error-prone; `Stages` is named and can be built step by step. **Why validate in the constructor?** To prevent a null stage crashing mid-simulation; `MissingStageThrows` checks all ten cases individually.
**Tests:** `Interfaces.LinkSimulatorConstructionSucceeds` (`:130-133`), `Interfaces.NullConfigThrows` (`:135-137`), `Interfaces.MissingStageThrows` (`:139-187`).
**Try it:** `ctest --preset release -R Interfaces`.

---

# Part G — `src/main.cpp` (85 lines) — **structure, then function-by-function**

**Purpose:** CLI `ofdm_sim` with `--describe` and `--validate-only` (sections 6.8 and 9.3). **Uses:** `<iomanip>`, `<iostream>`, `<string>`, `<CLI/CLI.hpp>`, `ofdm/core/config.hpp`.

### Structure

1. `:12-44` `printDescribe(cfg)` in an anonymous namespace.
2. `:48-85` `main`.

### `printDescribe` (`:12-44`)

- `:13` `const ofdm::Derived d = ofdm::derive(cfg);`
- `:15` `profile`; `:16-17` line `N / K / N_CP / D_f` with `setw(19)`.
- `:19-20` `F_s` with `fixed` and 3 decimals (shown in MHz) and `T_s` in ns with 2 decimals; `:21-22` `T_u / T_CP / T_sym` in µs; `:23-24` `T_frame` in ms with 4 decimals + symbol count.
- `:26-27` `pilots / data / null per symbol` and `data RE per frame`.
- `:29-30` `efficiency eta` with 4 decimals.
- `:31-33` channel type/pdp, `L-1 = channelMaxDelay` samples, `rho = ...` (4 decimals).
- `:35-43` header and three modulation rows using `ofdm::toString(pm.m)`, `bitsPerFrame`, `packetsPerFrame`, `paddingBits`, `peakGoodputBps/1e6` (3 decimals), and `peakSe`. Uses `setw`/`std::left`/`std::right` for alignment. Output must match `tests/data/describe_default.txt` and `describe_demo.txt` **byte for byte** (CLI tests).

### `main` (`:48-85`)

- `:49-52` `CLI::App app{"OFDM adaptive-modulation link-level simulator"}`; three variables `configPath`, `describe=false`, `validateOnly=false`.
- `:54` required `--config` with `check(CLI::ExistingFile)`; `:55-56` two flags; `:57` `describeFlag->excludes(validateFlag)`.
- `:59-70` `app.parse` in `try`: `CallForHelp` → print help and `return 0`; `CallForAllHelp` → full help and `return 0`; `CLI::ParseError` → `usage error: ...` to stderr and `return 2`.
- `:72-84` main `try`: `cfg = loadConfig(configPath)`; if `validateOnly` → print `"OK: " << cfg->profile` and `return 0`; else `printDescribe(*cfg)`; if `!describe` print `"(simulation engine: Phase 2, WBS 2.7)"` and `return 0`; any `ConfigError` → `"configuration error: ..."` to stderr and `return 1`.

**Why these two flags?** In Phase 1 there is no simulation engine; `--validate-only` serves CI/config scripts and `--describe` shows derived values and supports golden tests. `--describe` alone prints the description and no "simulation engine" line because `:79` runs only when `!describe`. **Why exit code 2 for usage errors and 1 for configuration errors?** Conventional CLI separation (usage/syntax error vs invalid data); CLI tests lock this split.
**Tests:** 11 CLI tests (`cli_describe_default` through `cli_help`) in `CMakeLists.txt:95-125` and golden files; real outputs in `07` and `08`.
**Try it:** `./build/release/ofdm_sim --config configs/default.json --describe` (full output in `07`).
