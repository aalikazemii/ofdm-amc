# 07 — Tests: GoogleTest, CTest, the Full Test Suite, and Mutation Testing

## 7.1 What a unit test is

A **unit test** exercises one small unit of behaviour (a function, a class, a configuration rule) in isolation and asserts expected results. It should fail for the right reason when behaviour regresses. This repository has 170 GoogleTest declarations (some parameterised, expanding to 190 CTest cases) compiled into one `unit_tests` executable and 14 CLI tests registered directly with CTest: **204 CTest tests** in total.

Real run of the release preset:

```text
$ ctest --preset release --output-on-failure | tail -8
...
Start 204: cli_run_bad_output
204/204 Test #204: cli_run_bad_output ... Passed 0.01 sec

100% tests passed, 0 tests failed out of 204

Total Test time (real) = 3.12 sec
```

and of the ASan/UBSan preset after it was configured and built:

```text
$ ctest --preset asan --output-on-failure | tail -4

100% tests passed, 0 tests failed out of 204

Total Test time (real) = ...
```

`ctest --preset release -N | tail -5` lists the 204 registered tests, ending with `Total Tests: 204`.

## 7.2 GoogleTest basics used in this repository

### `TEST(suite, name)`

```cpp
// tests/test_fft.cpp:174-176
TEST(Fft, BadArguments) {
    EXPECT_THROW(static_cast<void>(makeFftEngine(1)), ConfigError);
    EXPECT_THROW(static_cast<void>(makeFftEngine(64, "nope")), ConfigError);
```

`TEST(Suite, Name)` defines a test whose CTest name is `Suite.Name`. `EXPECT_THROW(expr, Type)` asserts that evaluating `expr` throws `Type`; failure is recorded and the test continues. `static_cast<void>(...)` suppresses an unused-result warning when discarding the returned `unique_ptr`.

### `TEST_P` + `INSTANTIATE_TEST_SUITE_P`

```cpp
// tests/test_fft.cpp:44-48, 58-70
class FftSizes : public ::testing::TestWithParam<std::size_t> {};

TEST_P(FftSizes, RoundTrip) {
    const std::size_t n = GetParam();
    const auto fft = makeFftEngine(n);
    ...
}

INSTANTIATE_TEST_SUITE_P(Sizes, FftSizes, ::testing::Values(std::size_t{64}, std::size_t{100}, std::size_t{256},
                                                            std::size_t{1024}));
```

`TEST_P` defines a parameterised test; `GetParam()` returns the current parameter value. `INSTANTIATE_TEST_SUITE_P(prefix, fixture, generator, nameFn?)` expands it into one CTest test per value, named `prefix/Fixture.TestName/value`. With four sizes and two `TEST_P`s, this creates eight CTest entries: `Sizes/FftSizes.RoundTrip/64`, ..., `Sizes/FftSizes.Parseval/1024`.

Config reject tests use a struct parameter and a naming lambda:

```cpp
// tests/test_config.cpp:134-145, 157-160, 174-175
struct RejectCase {
    std::string name;
    std::vector<std::pair<std::string, json>> patches;
    std::string rule;
};

class ConfigReject : public ::testing::TestWithParam<RejectCase> {};

TEST_P(ConfigReject, ThrowsWithRuleId) {
    json j = loadJsonFile("configs/default.json");
    for (const auto& [pointer, value] : GetParam().patches) {
        j[json::json_pointer(pointer)] = value;
    }
    ...
}

INSTANTIATE_TEST_SUITE_P(
    Rules, ConfigReject,
    ::testing::Values(
        RejectCase{"V1_nfft", {{"/ofdm/n_fft", 8}}, "V1"},
        ...
    [](const ::testing::TestParamInfo<RejectCase>& tc) { return tc.param.name; });
```

The lambda supplies the last name component, so the 15 CTest names are `Rules/ConfigReject.ThrowsWithRuleId/V1_nfft`, ..., `.../V14_snr_order`. Each test loads `configs/default.json`, patches one JSON pointer, calls `configFromJson`, and requires a `ConfigError` whose message contains `[Vn]`. The loop iterates over `GetParam().patches`, so a case can patch several fields (as `V11_sampling` does: PDP `EVA` and pilot spacing 32).

### `EXPECT_*` vs `ASSERT_*`

`EXPECT_*` records a failure and **continues** the test; `ASSERT_*` records a failure and **returns immediately** from the test function. `ASSERT` is used when continuing would be unsafe, e.g. before indexing:

```cpp
// tests/test_frame_layout.cpp:73-77
    const auto& bins = layout.activeBins();
    const auto& logical = layout.logicalIndex();
    ASSERT_EQ(bins.size(), 200u);
    EXPECT_EQ(bins[0], 156);
```

If `bins.size()` were not 200, indexing `bins[199]` later could crash; `ASSERT_EQ` stops first. Other macros used: `EXPECT_EQ`/`NE`/`LT`/`LE`/`GT`, `EXPECT_TRUE`, `EXPECT_NEAR`, `EXPECT_DOUBLE_EQ`, `EXPECT_THROW`, `EXPECT_NO_THROW`, `EXPECT_TRUE(in.good()) << rel;` (streaming an explanatory message), and `SUCCEED()`.

### Tolerances

- `EXPECT_EQ` on integers, enums, strings, exact JSON: no tolerance. Used for counts, indices, bitstrings, API contracts, and determinism checks.
- `EXPECT_NEAR(actual, expected, absTol)` checks `|actual - expected| <= absTol`; used for floating-point values where rounding is expected.
- `EXPECT_DOUBLE_EQ(a, b)` checks equality within a few ULPs (GoogleTest default `4 * epsilon`); used when both sides are computed by the same simple arithmetic.
- `EXPECT_LT(std::abs(a - b), tol)` is used for vector comparisons (e.g. FFT round trip).
- The `expectRel` helper in `test_config.cpp:32-34` checks relative error: `|actual - expected| <= relTol * |expected|` with default `relTol = 1e-12`.

### How CTest discovers and runs tests

CMake's `gtest_discover_tests(unit_tests)` runs the test executable at build time with `--gtest_list_tests` and writes a CTest file (`unit_tests[1]_tests.cmake`) containing one `add_test` per GoogleTest case. At test time, each CTest entry invokes `unit_tests --gtest_filter=<that test>`. CTest runs them (in parallel if `-j` is given), reports pass/fail and timing; `--output-on-failure` shows captured test output only on failure. You can run one test with `ctest --preset release -R '^Fft\.DeltaTransformsToConstant$'` or list/run directly with `./build/release/unit_tests --gtest_filter='Fft.Delta*'`:

```text
$ ./build/release/unit_tests --gtest_filter='Fft.Delta*'
Running main() from .../googletest/src/gtest_main.cc
Note: Google Test filter = Fft.Delta*
[==========] Running 1 test from 1 test suite.
[----------] Global test environment set-up.
[----------] 1 test from Fft
[ RUN      ] Fft.DeltaTransformsToConstant
[       OK ] Fft.DeltaTransformsToConstant (0 ms)
[----------] 1 test from Fft (0 ms total)
...
[  PASSED  ] 1 test.
```

The 14 CLI tests are registered by `ofdm_cli_test` / `add_test` and run `cmake -P cmake/RunAndCheck.cmake` as described in `05`.

## 7.3 All test suites

### `tests/test_fft.cpp` — 6 regular + 8 parameterised = 14 CTest tests

| # | CTest name | Source | What it checks | Rule protected | Tolerance and why |
|---|---|---|---|---|---|
| 1 | `Fft.ForwardMatchesDefinition` | `test_fft.cpp:72-91` | `forward` output at selected bins for `N=64,256` equals direct DFT sum with `1/sqrt(N)` | C2, `[DFT-1]` | abs `< 1e-10`: direct `O(N²)` sum accumulates trig/rounding error differently from FFT |
| 2 | `Fft.InverseMatchesDefinition` | `test_fft.cpp:93-110` | `inverse` output at selected bins for `N=64` equals direct Hermitian sum with `1/sqrt(N)` | C2, `[DFT-1]` | abs `< 1e-10`: same reason |
| 3 | `Fft.InPlaceIsBitIdentical` | `test_fft.cpp:112-125` | in-place `forward(x,x)` is bit-identical (real and imag) to out-of-place `forward(x,y)` for `N=256` | DP1/IFftEngine contract | exact `EXPECT_EQ`: same arithmetic/memory order, so exact match required |
| 4 | `Fft.CircularConvolutionTheorem` | `test_fft.cpp:127-158` | direct circular convolution of random `x` with 3-tap `h`; verifies `Y[k] == H_plain[k]*X[k]` | C2, `[DFT-1]`, section `02.3` | abs `< 1e-12`: floating convolution and FFT agree to ~1e-14; 1e-12 catches wrong √N scaling |
| 5 | `Fft.DeltaTransformsToConstant` | `test_fft.cpp:160-172` | unitary FFT of delta at 0 is constant `1/sqrt(64)` | C2, `[DFT-1]` | real near `expected` to `1e-15`, imag near 0 to `1e-15`: only one scaling operation, no sum, so tight |
| 6 | `Fft.BadArguments` | `test_fft.cpp:174-184` | `makeFftEngine(1)` and unknown backend throw `ConfigError`; wrong buffer sizes throw `std::invalid_argument` | DP1, API precondition | exception type only; no numeric tolerance |
| 44 | `Sizes/FftSizes.RoundTrip/64` | `test_fft.cpp:46-56`, inst. `:69-70` | random signal of size 64 survives forward→inverse with max abs diff `< 1e-12` | C2 inverse pair | `1e-12` allows accumulated double rounding over 64 points |
| 45 | `Sizes/FftSizes.RoundTrip/100` | same | same for non-power-of-two `N=100` | C2/PocketFFT supports arbitrary sizes | `1e-12` as above |
| 46 | `Sizes/FftSizes.RoundTrip/256` | same | same for default FFT size 256 | C2 | `1e-12` as above |
| 47 | `Sizes/FftSizes.RoundTrip/1024` | same | same for large `N=1024` | C2 | `1e-12` still safe for 1024-point round trip |
| 48 | `Sizes/FftSizes.Parseval/64` | `test_fft.cpp:58-67`, inst. `:69-70` | `|energy(X)-energy(x)| <= 1e-12*energy(x)` for `N=64` | C2 Parseval | relative `1e-12*ex`: scale-independent check of energy preservation |
| 49 | `Sizes/FftSizes.Parseval/100` | same | Parseval for `N=100` | C2 | relative `1e-12` |
| 50 | `Sizes/FftSizes.Parseval/256` | same | Parseval for `N=256` | C2 | relative `1e-12` |
| 51 | `Sizes/FftSizes.Parseval/1024` | same | Parseval for `N=1024` | C2 | relative `1e-12` |

### `tests/test_config.cpp` — 10 regular + 15 parameterised = 25 CTest tests

| # | CTest name | Source | What it checks | Rule protected | Tolerance and why |
|---|---|---|---|---|---|
| 7 | `Config.ShippedConfigsValid` | `test_config.cpp:70-73` | both `configs/default.json` and `demo.json` load without throwing | schema + V1–V14 | none (no exception) |
| 8 | `Config.Immutability` | `test_config.cpp:75-78` | `decltype(loadConfig(...))` is exactly `std::shared_ptr<const SimConfig>` at compile time | immutability contract | `static_assert`, no tolerance |
| 9 | `Config.RoundTrip` | `test_config.cpp:80-89` | JSON→config→JSON equals the first JSON for default and demo (key-by-key, including numeric types) | serialisation schema | exact `json ==`; integers exact, doubles written back unchanged from stored values |
| 10 | `Config.DerivedDefault` | `test_config.cpp:91-94` (helper `:36-68`) | all default timing/counts/efficiency/rho/maxDelay and `PerMod` values | `derive()`, `[GRID]`, overhead, `[CH-2]` | relative `1e-12` (`expectRel`) for computed doubles; exact ints/enums; double computations have a few rounding ops, 1e-12 is far above epsilon (~2e-16) and catches any formula change |
| 11 | `Config.DerivedDemo` | `test_config.cpp:96-123` | demo profile derived values: `F_s=0.96 MHz`, `13/39/12`, `546`, `eta=0.6`, `rho=0.93525...`, 1/2/3 packets, padding 52/104/156 | same | relative `1e-12`; exact ints |
| 12 | `Config.SnrPoints` | `test_config.cpp:125-132` | demo sweep `[0,30,3]` has 11 points: first 0, last 30, second 3 | sweep semantics | `EXPECT_DOUBLE_EQ` for values 0, 3, 30 (exactly representable and computed by simple `start+i*step`) |
| 13 | `Config.UnknownKey` | `test_config.cpp:177-186` | adding `ofdm.n_cp_len` raises `ConfigError` containing `"unknown key 'ofdm.n_cp_len'"` | strict schema (`checkKeys`) | substring match, no tolerance |
| 14 | `Config.TypeError` | `test_config.cpp:188-192` | `n_fft` as string `"256"` raises `ConfigError` (nlohmann type error wrapped) | V1/schema type checking | exception type only |
| 15 | `Config.MissingFileAndMalformedJson` | `test_config.cpp:194-198` | missing file, malformed JSON, and unknown-key fixtures all raise `ConfigError` | parser error handling | exception type only |
| 16 | `Config.AllowIsi` | `test_config.cpp:200-205` | ETU with `allow_isi: true` does not throw (V10 escape hatch) | V10 exception path | no exception |
| 52 | `Rules/ConfigReject.ThrowsWithRuleId/V1_nfft` | `test_config.cpp:142-155`, inst. `:157-175` | `n_fft=8` must throw with `[V1]` | V1 | message substring `[V1]` |
| 53 | `.../V2_odd` | same | `n_active_subcarriers=201` (odd) throws `[V2]` | V2 | `[V2]` |
| 54 | `.../V2_large` | same | `n_active_subcarriers=256` (`> N-2`) throws `[V2]` | V2 | `[V2]` |
| 55 | `.../V3_neg_cp` | same | `n_cp=-1` throws `[V3]` | V3 | `[V3]` |
| 56 | `.../V4_zero_symbols` | same | `n_symbols_per_frame=0` throws `[V4]` | V4 | `[V4]` |
| 57 | `.../V5_pilot_spacing` | same | `pilot_spacing=200` leaves `<2` pilots, throws `[V5]` | V5 | `[V5]` |
| 58 | `.../V6_zero_spacing` | same | `subcarrier_spacing_hz=0` throws `[V6]` | V6 | `[V6]` |
| 59 | `.../V7_payload` | same | `payload_bits_per_packet=1001` (not multiple of 8) throws `[V7]` | V7 | `[V7]` |
| 60 | `.../V8_too_big_payload` | same | payload 8000 does not fit in one QPSK frame, throws `[V8]` | V8 | `[V8]` |
| 61 | `.../V9_pdp` | same | `pdp="XYZ"` throws `[V9]` | V9 | `[V9]` |
| 62 | `.../V10_etu_cp` | same | ETU needs `d_max=19 > CP=18`, throws `[V10]` | V10 | `[V10]` |
| 63 | `.../V11_sampling` | same | EVA + `pilot_spacing=32` violates `32*11>256`, throws `[V11]` | V11 | `[V11]` |
| 64 | `.../V12_equalizer` | same | `equalizer="magic"` throws `[V12]` | V12 | `[V12]` |
| 65 | `.../V13_target_per` | same | `target_per=1.5` (outside 0..1) throws `[V13]` | V13 | `[V13]` |
| 66 | `.../V14_snr_order` | same | `snr_db=[10,0,1]` (stop<start) throws `[V14]` | V14 | `[V14]` |

### `tests/test_rng.cpp` — 4 tests

| # | CTest name | Source | What it checks | Rule protected | Tolerance and why |
|---|---|---|---|---|---|
| 17 | `Rng.ComplexNoiseStatistics` | `test_rng.cpp:16-43` | 400,000 samples with `variance=0.25`: mean `|v|^2 ≈ 0.25`, each component variance `≈ 0.125`, `|mean(v²)| < 0.0025` (circular symmetry) | C5 CAWGN + C10 streams | statistical: mean norm within 1%, var re/im within 1.5% of `variance/2`, `meanSq<0.0025`; standard errors at N=400,000 are ≈0.4% of variance, so these bounds are several sigma wide and deterministic for the fixed seed; the pseudorandom seed makes the test itself deterministic |
| 18 | `Rng.Determinism` | `test_rng.cpp:52-56` | `drawBits(42,3,256)` twice yields identical bit vectors | C10 reproducibility | exact equality |
| 19 | `Rng.StreamIndependence` | `test_rng.cpp:58-62` | `(42,3)` and `(42,4)` differ | C10 independent per-stream seeding | exact inequality |
| 20 | `Rng.NoSeedPointCollision` | `test_rng.cpp:64-68` | `(seed=1,stream=1)` differs from `(seed=2,stream=0)` — the `seed+index` collision case | C10 stream-ID keying | exact inequality |

### `tests/test_frame_layout.cpp` — 7 tests

| # | CTest name | Source | What it checks | Rule protected | Tolerance and why |
|---|---|---|---|---|---|
| 21 | `FrameLayout.DefaultCounts` | `test_frame_layout.cpp:36-49` | default `N=256, K=200, 14 symbols, CP=18`, 25 pilots, 175 data, 56 null, 2450 data RE/frame, 274 samples/symbol, 3836 samples/frame | `[GRID-1..3]` | exact integers |
| 22 | `FrameLayout.DefaultSetsAreDisjointAndComplete` | `test_frame_layout.cpp:51-69` | active+null bins partition `[0,256)` each exactly once; DC 0 never active or logical; pilot+data positions partition `[0,200)` each once; data and null lists sorted | `[GRID-1..3]` | exact counts; no tolerance |
| 23 | `FrameLayout.DefaultGoldenValues` | `test_frame_layout.cpp:71-108` | specific bins: `bins[0..2]=156..158`, `[98]=254`, `[99]=255`, `[100]=1`, `[199]=100`; logical `-100..-1,1..100`; pilots `0,8,...`; first data 1..7,9,10; null bins 0,101..155 | `[GRID-1..3]` | exact integers; golden values from the logical→bin formula with modulo |
| 24 | `FrameLayout.DemoCounts` | `test_frame_layout.cpp:110-117` | demo `N=64, K=52, Df=4` → 13 pilots, 39 data, 12 null | `[GRID-1..3]` | exact integers |
| 25 | `Pn9.GoldenSequence` | `test_frame_layout.cpp:119-123` | first 64 PN9 bits equal exact 64-char gold string | `[PN-1]` | exact string equality |
| 26 | `Pn9.PeriodAndWeight` | `test_frame_layout.cpp:125-130` | first 511 PN9 bits contain exactly 256 ones | `[PN-1]` | exact counts |
| 27 | `Pilots.GoldenFirstEight` | `test_frame_layout.cpp:132-146` | first 8 pilot symbols have specified signs in `real*sqrt2`/`imag*sqrt2`; all 25 pilots have `norm == 1` | `[PN-2]`, C4 | signs compared to `1e-12` (dividing ±1 by `sqrt2` introduces ~1e-16); `std::norm(c)` near 1 to `1e-15` (unit-power contract exact mathematically) |

### `tests/test_pdp.cpp` — 6 tests

| # | CTest name | Source | What it checks | Rule protected | Tolerance and why |
|---|---|---|---|---|---|
| 28 | `Pdp.EpaGolden` | `test_pdp.cpp:29-32` (helper `:16-27`) | EPA at 3.84 MHz: delays `{0,1,2}`, powers `{0.9912052364..., 0.0061222879..., 0.0026724756...}`, sum 1, maxDelay 2 | `[CH-1]`, C9 rounding | `EXPECT_NEAR` powers and sum `1e-14`: computed via `pow(10, dB/10)`, sum, divide; libm error ~few ulp, 1e-14 allows implementation drift while catching tap/rounding bugs; delays exact |
| 29 | `Pdp.EvaGolden` | `test_pdp.cpp:34-38` | EVA delays `{0,1,3,4,7,10}` and six listed powers | `[CH-1]` | powers `1e-14`, exact delays |
| 30 | `Pdp.EtuGolden` | `test_pdp.cpp:40-44` | ETU delays `{0,1,2,6,9,19}` and six listed powers | `[CH-1]` | powers `1e-14`, exact delays |
| 31 | `Pdp.ExponentialGolden` | `test_pdp.cpp:46-60` | `exponentialPdp(5, 1.5)`: delays `0..4`, five listed powers, sum 1, maxDelay 4 | `[CH-1]` | powers and sum `1e-14`; uses `exp`, same reasoning |
| 32 | `Bessel.ReferenceValues` | `test_pdp.cpp:62-67` | `J0(0)=1`, `J0(2.404825557695773)≈0`, `J0(1)=0.7651976865579666`, `J0(10)=-0.2459357644513483` | `[CH-2]` portable J0 | `1e-13` (and `<1e-13` at the zero): midpoint rule accuracy claimed ~1e-13; gives headroom over exact double reference |
| 33 | `Bessel.DopplerCorrelation` | `test_pdp.cpp:69-74` | `rhoFromDoppler(5, T_frame)=0.9997537888205759`, `70 Hz→0.9523187909404301`, `300 Hz→0.2917059672777706` | `[CH-2]`, Jakes | `1e-12`: combines `besselJ0` (a few 1e-13) with argument multiplication; 1e-12 catches formula/frequency errors |

### `tests/test_workspace.cpp` — 2 tests

| # | CTest name | Source | What it checks | Rule protected | Tolerance and why |
|---|---|---|---|---|---|
| 34 | `Workspace.DefaultLayoutSizes` | `test_workspace.cpp:11-26` | default workspace buffer sizes: 14700, 2450, 3584, 3836, 2800, 256 as listed | preallocation layout (section 5.5) | exact `size_t` equality |
| 35 | `Workspace.PointersAreStable` | `test_workspace.cpp:28-55` | calling each accessor repeatedly returns the same `data()` pointer for all 11 buffers (no reallocation) | zero-allocation hot-loop design, span validity | exact pointer equality |

### `tests/test_interfaces.cpp` — 8 tests

| # | CTest name | Source | What it checks | Rule protected | Tolerance and why |
|---|---|---|---|---|---|
| 36 | `Interfaces.AllStubsConstruct` | `test_interfaces.cpp:119-128` | `StubFft`, `modulationIndex`, `order`, `bitsPerSymbol`, `toString`, CRC check value, noise-variance function return expected values | frozen interfaces, C1/C8, helper functions | exact ints/strings; `noiseVariance>0` checked with `GT` |
| 37 | `Interfaces.LinkSimulatorConstructionSucceeds` | `test_interfaces.cpp:130-133` | valid config + all stub stages constructs `LinkSimulator` without throwing | DP2, DI constructor | no exception |
| 38 | `Interfaces.NullConfigThrows` | `test_interfaces.cpp:135-137` | `LinkSimulator(nullptr, stages)` throws `std::invalid_argument` | DI precondition | exception type |
| 39 | `Interfaces.MissingStageThrows` | `test_interfaces.cpp:139-187` | nulling each of 3 modulators + 8 other stages in turn causes `std::invalid_argument` | DI precondition | exception type; checks all 11 stage slots |
| 40 | `Interfaces.FeedbackChannelDelayTwo` | `test_interfaces.cpp:189-195` | with delay 2, outputs are `QPSK, QPSK, QAM64, QAM16` for inputs `QAM64, QAM16, QPSK, QPSK` | `[LA-5]` feedback delay | exact enum equality |
| 41 | `Interfaces.FeedbackChannelDelayZero` | `test_interfaces.cpp:197-202` | delay 0 returns inputs immediately | `[LA-5]` | exact enum equality |
| 42 | `Interfaces.LinkMetricsAccumulation` | `test_interfaces.cpp:204-218` | two frames: `per=0.25`, `ber=8/8320`, `goodputBps(1e-3)=3.072e6` | `[MET-1..3]` | `EXPECT_DOUBLE_EQ`: expectations use the same arithmetic expressions and simple values, so exact within ULP tolerance |
| 43 | `Interfaces.ModulationIndexRoundTrip` | `test_interfaces.cpp:220-227` | `modulationIndex` and `modulationFromIndex` are inverses for all three modulations | enum/index mapping contract | exact integers |

### `tests/test_crc16.cpp` — 8 tests (activity 2.1)

| # | CTest name | Source | What it checks | Rule protected | Tolerance and why |
|---|---|---|---|---|---|
| 1 | `Crc16.CheckValue` | `test_crc16.cpp` | ASCII `"123456789"` as 72 bits gives `kCrcCheck` (`0x29B1`) | C7, `[CRC-1]` | exact 16-bit value |
| 2 | `Crc16.KnownValues` | `test_crc16.cpp` | 1024 zeros `0xF00A`, 1024 ones `0x1DA3`, `pn9(1024)` `0x1C02` | C7, `[CRC-1]`, `[PN-1]` | exact values |
| 3 | `Crc16.EmptyInput` | `test_crc16.cpp` | empty bit string gives initial register `0xFFFF` | C7, `[CRC-1]` | exact value |
| 4 | `Crc16.AppendedCrcGivesZero` | `test_crc16.cpp` | appended CRC makes `check` true for payload lengths 1, 7, 16, 100, 1024 | C7, `[CRC-1]` | boolean exact; random payloads from fixed seeds |
| 5 | `Crc16.EverySingleErrorIsDetected` | `test_crc16.cpp` | every single-bit flip in a 1040-bit packet makes `check` false | C7, `[CRC-1]` | boolean exact; all 1040 positions tried |
| 6 | `Crc16.EveryBurstUpTo16BitsIsDetected` | `test_crc16.cpp` | every 2..16-bit burst at every start position, flipping first, last and random interior bits, makes `check` false | C7, `[CRC-1]` | boolean exact; deterministic RNG for interior bits |
| 7 | `Crc16.WriteOrder` | `test_crc16.cpp` | `0x8001` serialises MSB-first as `1`, fourteen `0`s, `1` | C6, C7, `[CRC-1]` | exact bit sequence |
| 8 | `Crc16.WrongSizeThrows` | `test_crc16.cpp` | `write` with 15 or 17 output positions throws `std::invalid_argument` | API precondition | exception type only |

### `tests/test_bit_source.cpp` — 13 tests (activity 2.1)

| # | CTest name | Source | What it checks | Rule protected | Tolerance and why |
|---|---|---|---|---|---|
| 9 | `BitSource.PacketsAndPadding` | `test_bit_source.cpp` | packet size 1040; table for 4900/9800/14700; same counts as `derive()` for both shipped configs; exact 1040/1039 boundaries | `[PKT-1]`, `[PKT-2]` | exact integers |
| 10 | `BitSource.FrameHasValidCrcs` | `test_bit_source.cpp` | after `fillFrame`, every complete packet passes `Crc16::check` for all three modulations | `[PKT-1]`, C7 | boolean exact |
| 11 | `BitSource.PayloadAndPaddingAreTheRawRandomBits` | `test_bit_source.cpp` | payload and padding equal one raw `Rng::bits` call from the same seed/stream; CRC positions may differ | `[PKT-2]`, C10 | exact bit equality |
| 12 | `BitSource.RandomStreamPosition` | `test_bit_source.cpp` | bits after `fillFrame` match the bits after one raw `Rng::bits` call of the frame length | C10, `[PKT-2]` | exact bit equality |
| 13 | `BitSource.SameSeedSameFrame` | `test_bit_source.cpp` | same seed/stream reproduces a frame; another stream gives another frame | C10 | exact equality/inequality |
| 14 | `BitSource.NoErrors` | `test_bit_source.cpp` | identical sent/received frames report zero errors, `bits=4160`, `goodPayloadBits=4096`, modulation preserved | `[MET-1]` | exact counters |
| 15 | `BitSource.PaddingErrorsAreIgnored` | `test_bit_source.cpp` | errors only in padding produce no bit or packet errors | `[MET-1]`, `[PKT-2]` | exact counters |
| 16 | `BitSource.TwoErrorsInOnePacket` | `test_bit_source.cpp` | two errors in one packet: 2 bit errors, 1 packet error, `goodPayloadBits=3072` | `[MET-1]` | exact counters |
| 17 | `BitSource.PacketBorder` | `test_bit_source.cpp` | errors at bits 1039 and 1040 produce 2 packet errors | `[MET-1]`, `[PKT-1]` | exact counters |
| 18 | `BitSource.ErrorInvisibleToCrc` | `test_bit_source.cpp` | flips at 100, 104, 111, 116: 4 bit errors, 1 packet error, 0 CRC failures | `[MET-1]`, C7 | exact counters; packet errors come from bit comparison |
| 19 | `BitSource.FrameShorterThanOnePacket` | `test_bit_source.cpp` | 1039-bit frame has 0 packets, all counters 0, inputs unchanged | `[PKT-1]`, `[MET-1]` | exact counters and unchanged bits |
| 20 | `BitSource.WrongSizesThrow` | `test_bit_source.cpp` | unequal sent/received sizes and non-positive payload lengths throw `std::invalid_argument` | API precondition | exception type only |
| 21 | `BitSource.GoldenData` | `test_bit_source.cpp` | every `crc`, `packets`, `frames` and `counts` entry in `tests/golden/crc.json` | `[CRC-1]`, `[PKT-1]`, `[PKT-2]`, `[MET-1]`, C7, C10 | exact values; independent Python reference |

### `tests/test_qam.cpp` — 15 tests (activity 2.2)

| CTest name | What it checks | Rule protected | Tolerance and why |
|---|---|---|---|
| `QamModulator.Properties` | `modulation()` and `bitsPerSymbol()` for QPSK, 16-QAM and 64-QAM | `[MAP-1]` | exact |
| `QamModulator.UnitAverageEnergy` | average of `|s|^2` over all `M` constellation points is 1 | C4 | `1e-12` absolute |
| `QamModulator.LevelTable` | every level in Section 3.1 on the real and imaginary axes | `[MAP-1]` | `1e-15` absolute |
| `QamModulator.Examples` | the three worked examples `01`, `1011`, `101100` | `[MAP-1]` | `1e-12` absolute |
| `QamModulator.GrayNeighbours` | nearest pairs of constellation points differ in exactly one bit | `[MAP-1]` | distance equality within `1e-12` relative |
| `QamModulator.AllPointsRoundTrip` | mapping then hard demapping returns the original bits for all `M` points | `[MAP-1]`, `[MAP-2]` | exact bits |
| `QamModulator.MillionBitsWithoutNoise` | 1,200,000 random bits map and demap with zero mismatches | `[MAP-1]`, `[MAP-2]` | exact bits |
| `QamModulator.DecisionIsNearestPoint` | 100,000 noisy symbols match an exhaustive search over all `M` points | `[MAP-2]` | exact bit match |
| `QamModulator.FarOutside` | `±1e6`, `±1e300` and `±inf` select the outer level on each axis | `[MAP-2]` | exact bits |
| `QamModulator.ZeroGivesPositiveLevel` | symbol `0` selects the positive level `+1` on both axes | `[MAP-2]` | exact bits and `1e-15` level |
| `QamModulator.NotANumber` | NaN on either or both axes gives the lowest level without UB | `[MAP-2]` | exact bits |
| `QamModulator.WrongSizesThrow` | one bit too many or too few throws `std::invalid_argument` in `map` and `demapHard` | API precondition | exception type only |
| `QamModulator.EmptyInput` | zero bits and zero symbols are accepted | API precondition | no exception |
| `QamModulator.InvalidModulationThrows` | invalid modulation values (`0, 1, 2, 3, 8, 32`) throw `std::invalid_argument` | API precondition | exception type only |
| `QamModulator.GoldenData` | all `constellations`, `frames` and `decisions` entries of `tests/golden/qam.json` | `[MAP-1]`, `[MAP-2]`, C4, C6 | symbols within `1e-9` relative; bits exact |

### `tests/test_ofdm_tx.cpp` — 13 tests (activity 2.3)

| CTest name | What it checks | Rule protected | Tolerance and why |
|---|---|---|---|
| `OfdmModulator.GridPlacement` | sequential data values land in the right rows and active bins, and pilot symbols occupy every row, for default and demo layouts | `[GRID-3]` | exact equality |
| `OfdmModulator.NullBinsAreZero` | all `N - K` null bins are exactly zero in every row even after a dirty buffer | `[GRID-3]` | exact zero |
| `OfdmModulator.OldValuesAreErased` | a buffer filled with unrelated values produces the same grid as a clean one | `[GRID-3]` | exact equality |
| `OfdmModulator.SingleBin` | single bin `k=1` gives `exp(j 2 pi n/N)/sqrt(N)` and magnitude `1/16` for `N=256` | `[OFDM-1]` | `1e-15` absolute |
| `OfdmModulator.CyclicPrefix` | each symbol's first `N_CP` samples exactly copy its last `N_CP` useful samples | `[OFDM-2]` | exact equality |
| `OfdmModulator.NoPrefix` | with `N_CP=0` output length is `nSymbols * N` and matches useful parts | `[OFDM-2]` | max error `< 1e-12` |
| `OfdmModulator.EnergyIsPreserved` | unitary IFFT preserves grid-row energy in every symbol | C2, `[OFDM-1]` | relative error `< 1e-12` |
| `OfdmModulator.AverageSamplePower` | QPSK useful-sample power equals `K/N = 0.78125` | `[GRID-3]`, `[OFDM-1]` | absolute `1e-12` |
| `OfdmModulator.ForwardFftReturnsTheGrid` | forward FFT of useful parts recovers every grid row | C2, `[OFDM-1]` | max error `< 1e-12` |
| `OfdmModulator.SymbolsAreIndependent` | changing symbol 5 data changes only samples `5*274` through `6*274-1` | `[OFDM-2]` | exact outside; at least one inside |
| `OfdmModulator.LayoutMayBeDestroyed` | modulator still produces identical grid and signal after the original layout object is destroyed | lifetime contract | exact grid; time max error `< 1e-12` |
| `OfdmModulator.WrongSizesThrow` | each of the four buffer arguments one value too short or too long throws `std::invalid_argument` | API precondition | exception type only |
| `OfdmModulator.GoldenData` | golden `frames` entries containing `grid`/`time`, plus all `tones` entries | `[GRID-3]`, `[OFDM-1]`, `[OFDM-2]` | max error / max value `< 1e-9` |

### `tests/test_ofdm_rx.cpp` — 11 tests (activity 2.4)

| CTest name | What it checks | Rule protected | Tolerance and why |
|---|---|---|---|
| `OfdmDemodulator.ReturnsTheGrid` | transmitter followed by receiver returns the original grid for default and demo layouts | `[OFDM-3]`, C2 | max error `< 1e-12` |
| `OfdmDemodulator.SingleTone` | samples `exp(+j 2 pi k n/N)/sqrt(N)` give 1 on bin `k` and 0 elsewhere for several tones | `[OFDM-3]`, C2 | absolute error `< 1e-12` |
| `OfdmDemodulator.PrefixIsIgnored` | corrupting every cyclic-prefix sample leaves the received grid exactly unchanged | `[OFDM-3]`, `[OFDM-2]` | exact equality |
| `OfdmDemodulator.DelayInsideThePrefix` | delays of 1, 10 and 18 samples multiply each grid bin by `exp(-j 2 pi k d/N)` | `[OFDM-3]`, `[OFDM-2]` | absolute error `< 1e-12` |
| `OfdmDemodulator.NullBinsAreKept` | a value placed on a null bin of the transmitted grid is returned by the receiver | `[OFDM-3]`, `[GRID-3]` | absolute error `< 1e-12` |
| `OfdmDemodulator.EnergyIsPreserved` | for random time samples, each grid row's energy equals the energy of its useful samples | `[OFDM-3]`, C2 | relative error `< 1e-12` |
| `OfdmDemodulator.NoPrefix` | with `N_CP=0` the grid is recovered from whole-symbol samples | `[OFDM-3]` | max error `< 1e-12` |
| `OfdmDemodulator.ExtractDataOrder` | sequential data values return from `buildGrid` and `extractData` in the same order without pilots | `[GRID-3]` | exact equality |
| `OfdmDemodulator.LayoutMayBeDestroyed` | demodulator still works after the original layout object is destroyed | lifetime contract | max error `< 1e-12` |
| `OfdmDemodulator.WrongSizesThrow` | each of the four buffer arguments one value too short or too long throws `std::invalid_argument` | API precondition | exception type only |
| `OfdmDemodulator.GoldenData` | all `raw` and `frames` entries in `tests/golden/ofdm_rx.json` | `[OFDM-3]`, `[GRID-3]`, `[MAP-2]`, `[MET-1]` | raw max error / max value `< 1e-9`; decided bits and six counters exact |

### `tests/test_ofdm_rx.cpp` — `Loopback` suite (AC-3, ideal channel)

| CTest name | What it checks | Rule protected | Tolerance and why |
|---|---|---|---|
| `Loopback.Qpsk` | 1000 default-config frames through the complete bit-to-bit chain: 4,160,000 counted bits | AC-3, `[OFDM-3]`, `[MAP-2]`, `[MET-1]` | zero bit errors, packet errors and CRC failures |
| `Loopback.Qam16` | 1000 default-config frames: 9,360,000 counted bits | AC-3, `[OFDM-3]`, `[MAP-2]`, `[MET-1]` | zero errors |
| `Loopback.Qam64` | 1000 default-config frames: 14,560,000 counted bits | AC-3, `[OFDM-3]`, `[MAP-2]`, `[MET-1]` | zero errors |
| `Loopback.DemoConfiguration` | 100 demo-config frames for each of QPSK, 16-QAM and 64-QAM (104,000 / 208,000 / 312,000 counted bits) | AC-3, `[OFDM-3]`, `[MAP-2]`, `[MET-1]` | zero errors |

### `tests/test_awgn.cpp` — `AwgnChannel` suite, 5 tests (activity 2.5)

| CTest name | What it checks | Rule protected | Tolerance and why |
|---|---|---|---|
| `AwgnChannel.OutputEqualsInput` | `apply` copies every sample of a 300-sample input to the output, replacing old output values | `[CH-4]`, `[CH-5]` | exact equality |
| `AwgnChannel.FrequencyResponseIsOne` | `frequencyResponse` sets all 256 values to exactly `1 + 0j` | `[CH-4]` | exact equality |
| `AwgnChannel.NoDelay` | `maxDelay()` is 0 | `[CH-5]` | exact integer |
| `AwgnChannel.DrawsNoRandomNumbers` | after `advanceFrame`, the generator gives the same 512 bits as an unused generator with the same seed/stream | `[CH-4]`, `[CH-5]`, C5 | exact bits |
| `AwgnChannel.WrongSizesThrow` | `apply` throws `std::invalid_argument` when either input or output differs in size | API precondition | exception type only |

### `tests/test_awgn.cpp` — `Awgn` suite, 11 tests (activity 2.5)

| CTest name | What it checks | Rule protected | Tolerance and why |
|---|---|---|---|
| `Awgn.NoiseVarianceFormula` | `noiseVarianceFromSnrDb` at 0, 10, 20 and 3 dB gives 1, 0.1, 0.01 and 0.501187 | `[SNR-1]` | relative error `< 1e-6` |
| `Awgn.NoisePowerOnAllBins` | 200 noise-only frames with `sigma^2=0.1` through `demodulate`; average `|W|^2` on data, pilot and null bins | `[CH-4]`, `[SNR-1]`, C2, C3 | each average within 2% of `sigma^2` |
| `Awgn.NoiseIsSplitEqually` | same noise data: real and imaginary variances and their covariance on data bins | C3, C5 | `sigma^2/2` within 2%; `|E[re*im]| < 0.01 sigma^2` |
| `Awgn.NoiseDoesNotDependOnTheSignal` | same generator state gives the same noise for a zero input and an OFDM signal (`received - sent`) | `[CH-4]`, `[SNR-1]`, C5 | absolute error `< 1e-12` |
| `Awgn.EfficiencyEta` | `derive()` efficiency of the default configuration | `[MET-2]`, `[MET-3]` | absolute error `< 1e-12` from `0.8175182481751825` |
| `Awgn.GoodputWithoutErrors` | 10 noiseless frames for QPSK, 16-QAM and 64-QAM; `LinkMetrics` goodput and spectral efficiency versus `derive()` peaks | `[MET-2]`, `[MET-3]` | relative error `< 1e-12` |
| `Awgn.SameSeedSameErrors` | two 5-frame, 8 dB QPSK runs with the same seed/stream report identical error counters | C10 | exact integers |
| `Awgn.BerQpsk8dB` | 200 default-config frames at 8 dB, QPSK (theory `6.004e-3`) | `[SNR-1]`, `[MET-1]`, C5 | BER in `[5.08e-3, 7.05e-3]` |
| `Awgn.BerQam16At15dB` | 200 default-config frames at 15 dB, 16-QAM (theory `4.465e-3`) | `[SNR-1]`, `[MET-1]`, C5 | BER in `[3.78e-3, 5.24e-3]` |
| `Awgn.BerQam64At21dB` | 200 default-config frames at 21 dB, 64-QAM (theory `4.185e-3`) | `[SNR-1]`, `[MET-1]`, C5 | BER in `[3.57e-3, 4.88e-3]` |
| `Awgn.GoldenData` | lists `variances`, `noise`, `overhead` and `frames` in `tests/golden/awgn.json` | `[CH-4]`, `[CH-5]`, `[SNR-1]`, `[MET-2]`, `[MET-3]` | numbers relative error `< 1e-9`; frame error counts exact |

### `tests/test_tdl.cpp` — `TdlChannel` suite, calculation tests (activity 2.6)

| CTest name | What it checks | Rule protected | Tolerance and why |
|---|---|---|---|
| `TdlChannel.ImpulseResponse` | impulse output is nonzero only at the delays of EPA and EVA and nonzero there | `[CH-4]`, `[CH-3]` | exact zero outside delays; nonzero `> 1e-12` at delays |
| `TdlChannel.ApplyIsASumOfDelayedCopies` | random input equals the sum `h_l x[n-d_l]` built from the impulse response | `[CH-4]` | absolute error `< 1e-12` |
| `TdlChannel.EachFrameStartsEmpty` | two `apply` calls in the same frame with the same input give identical outputs | `[CH-4]` | exact equality |
| `TdlChannel.FrequencyResponse` | `H[k]` equals `sum h_l exp(-j 2 pi k d_l / N)` from the impulse response for `N = 256` and `64` | `[CH-5]` | absolute error `< 1e-12` |
| `TdlChannel.ReceivedGridIsHTimesX` | a full OFDM frame through a noise-free EPA, EVA or EXP channel gives `Y[k] = H[k] X[k]` on every bin and symbol | `[CH-4]`, `[CH-5]` | absolute error `< 1e-10` |
| `TdlChannel.MaxDelay` | `maxDelay()` is 2 for EPA and 10 for EVA at 3.84 MHz | `[CH-1]`, `[CH-3]` | exact integer |
| `TdlChannel.SameNumbersForEveryRho` | three `advanceFrame` calls leave the generator in the same state for `rho = 0, 0.5, 1` | `[CH-3]`, C5 | exact bits |
| `TdlChannel.RhoOneKeepsTheGains` | with `rho = 1` the impulse response is unchanged over 10 frames and is nonzero | `[CH-3]` | exact equality |
| `TdlChannel.UseBeforeFirstFrameThrows` | `apply` and `frequencyResponse` throw `std::logic_error` before `advanceFrame` | API precondition | exception type only |
| `TdlChannel.InvalidArgumentsThrow` | invalid profiles, invalid `rho` values and unequal `apply` sizes throw `std::invalid_argument`; boundary `rho = +-1` is accepted | API precondition | exception type only |
| `TdlChannel.GoldenData` | lists `profiles`, `correlations` and `cases` of `tests/golden/channel.json`, including all 5 frames of gains and the last response and counts | `[CH-3]`, `[CH-4]`, `[CH-5]`, C5 | numbers relative error `< 1e-9`; counters exact |

### `tests/test_tdl.cpp` — `TdlChannel` suite, statistics tests (activity 2.6)

| CTest name | What it checks | Rule protected | Tolerance and why |
|---|---|---|---|
| `TdlChannel.AverageGain` | EPA and EVA with `rho=0`, 100,000 frames, `N=16`: average `|H[k]|^2` over frames for every bin | `[CH-3]`, `[CH-5]`, `[CH-1]` | each bin within 2 % of 1 |
| `TdlChannel.PathPowers` | the same frames: average `|h_l|^2` of every path | `[CH-3]`, `[CH-1]` | each path within 5 % of `P_l` |
| `TdlChannel.FirstFrameHasFullPower` | 50,000 new EPA channels with `rho=0.5` and one generator: total power after the first `advanceFrame` | `[CH-3]` | average within 2 % of 1 |
| `TdlChannel.PowerStaysConstant` | EPA with `rho=0.5`, 100,000 frames: average total power | `[CH-3]` | average within 3 % of 1 |
| `TdlChannel.Correlation` | EPA at 5, 70 and 300 Hz over 100,000 frames: `sum Re(h[f] conj(h[f-1])) / sum |h[f-1]|^2` | `[CH-2]`, `[CH-3]` | measured value within 0.02 of `rho` |

### `tests/test_tdl.cpp` — `FadingLoopback` suite (AC-3, fading channel)

| CTest name | What it checks | Rule protected | Tolerance and why |
|---|---|---|---|
| `FadingLoopback.Epa` | 1000 noise-free frames for each modulation through the EPA channel with `rho` from 70 Hz, receiver divides data symbols by the true `H[k]` | AC-3, `[CH-3]`, `[CH-4]`, `[CH-5]`, `[MET-1]` | zero bit errors and zero packet errors |
| `FadingLoopback.Eva` | the same for EVA | AC-3, `[CH-3]`, `[CH-4]`, `[CH-5]`, `[MET-1]` | zero bit errors and zero packet errors |
| `FadingLoopback.PrefixEqualToTheDelay` | EVA, `N_CP=10` equal to `maxDelay()`, 64-QAM, 1000 frames | AC-3, `[CH-4]`, `[OFDM-3]` | zero bit errors |
| `FadingLoopback.PrefixTooShort` | EVA, `N_CP=4`, `rho=0`, 64-QAM, 1000 frames | `[CH-4]`, `[OFDM-3]` | BER between `1e-3` and `1e-2` |

### `tests/test_run_point.cpp` — `RunPoint` suite, 10 tests (activity 2.7)

| CTest name | What it checks | Rule protected | Tolerance and why |
|---|---|---|---|
| `RunPoint.NoNoise` | 300 dB, QPSK/16-QAM/64-QAM, 20 frames: zero bit errors and goodput/spectral efficiency equal the peak values of `derive()` | `[MC-1]`, `[MET-2]`, `[MET-3]`, C3 | relative error `< 1e-12`; only floating accumulation differs |
| `RunPoint.StopsWhenBothMinimaAreReached` | QPSK at 0 dB (all packets wrong): minima (10 errors, 7 frames) stop at 7 frames with 28 packets; minima (50 errors, 2 frames) stop at 13 frames with 52 packets | stop rule of `[MC-1]` | exact integer counters |
| `RunPoint.StopsAtMaxFrames` | 300 dB with `max_frames=9`: exactly 9 frames and zero bit errors | `[MC-1]` frame cap | exact integers |
| `RunPoint.SameSeedSameResult` | two 20-frame runs at 10 dB with the same seed and point index give equal counters and usage | C10 reproducibility | exact equality |
| `RunPoint.EveryPointHasItsOwnStream` | point indices 0 and 1 at the same 10 dB SNR give different bit errors | C10 per-point stream | exact inequality |
| `RunPoint.FeedbackDelay` | threshold policy with a cycling QPSK/16-QAM/64-QAM test policy, 9 noise-free frames: delays 1, 2, 3 give usage (4,3,2)/(5,2,2)/(5,2,2) and switches 8/7/6 | `[LA-5]` decision delay | exact integer counters |
| `RunPoint.FixedModulationAllowsDelayZero` | fixed policy with `feedback_delay_frames=0` runs 10 frames in 16-QAM with no switches | `[LA-5]` fixed-policy exception | exact integers |
| `RunPoint.GenieDelayThrows` | threshold policy with `feedback_delay_frames=0` throws `std::logic_error` before frames | `[LA-5]` unavailable genie policy | exception type only |
| `RunPoint.ReceiverBlocksGetTheRightData` | test stages check every span size and that `yData` contains the received data symbols while `hData` contains the estimate at the data positions, using distinct values per position | `[MC-1]`, `[GRID-3]` data ordering | exact equality on every data RE |
| `RunPoint.Placeholders` | ideal channel estimator writes 1, genie noise returns its constructor variance, identity equalizer copies `Y` and sets `postSnr=1/noiseVar`, CQI throws `std::logic_error`, fixed policy returns the configured modulation | section 4 Phase 2 placeholder contract | exact equality / exception type |

### `tests/test_monte_carlo_runner.cpp` — `MonteCarloRunner` suite, 6 tests (activity 2.7)

| CTest name | What it checks | Rule protected | Tolerance and why |
|---|---|---|---|
| `MonteCarloRunner.GoldenData` | the four configurations of `tests/golden/run_results.json` (`tests/golden/run/<name>.json`): every counter and usage value exact, `snr_db`, `ber`, `per`, `goodput_bps`, `spectral_efficiency` and the two Wilson bounds against the golden file | C10, `[MC-1]`, `[MET-1..3]` | integer fields exact; decimal fields relative error `< 1e-9` |
| `MonteCarloRunner.OrderDoesNotMatter` | running the points of `run_demo_qpsk.json` in reverse index order gives the same `PointResult` as `run()` | C10 per-point stream, `[MC-1]` | all counters and decimals exact equality |
| `MonteCarloRunner.CallsBackAfterEachPoint` | `run(onPoint)` invokes the callback once per point, in SNR order | `MonteCarloRunner::run` contract | exact count and SNR equality |
| `MonteCarloRunner.RejectsMissingBlocks` | each unsupported Phase 3 value (`channel.type=tdl`, `link_adaptation.policy=threshold`, `receiver.estimator=ls_linear`, `receiver.equalizer=mmse`, `receiver.noise_variance=null_bins`) and `configs/default.json` raise `ConfigError` naming the key and value; check order puts `channel.type` first | section 5.1 supported-block gate | substring match on key and value; exception type only |
| `MonteCarloRunner.IndexOutOfRangeThrows` | `runPoint(pointCount())` and a larger index throw `std::out_of_range` | `MonteCarloRunner::runPoint` precondition | exception type only |
| `MonteCarloRunner.NullConfigThrows` | a null `ConfigPtr` throws `std::invalid_argument` | `MonteCarloRunner` precondition | exception type only |

### `tests/test_result_writer.cpp` — `ResultWriter` suite, 8 tests (activity 2.7)

| CTest name | What it checks | Rule protected | Tolerance and why |
|---|---|---|---|
| `ResultWriter.Wilson` | 30/1000 gives low/high near 0.021094/0.042504; 0/1000 gives exact low 0 and high near 0.003827; 1000/1000 gives high exactly 1; 0/0 gives 0 and 1; negative errors/trials and errors > trials throw `std::invalid_argument` | `[MC-2]`, `[MET-1]` | `1e-6` absolute for the two rounded 6-decimal reference bounds; exact equality for boundary 0/1 values; exception type only |
| `ResultWriter.HeaderAndRows` | header line equals the 16-column header of section 5.2, every line has 16 comma-separated fields, line endings are `\n` only, and the file ends with a newline | `[MET-1..3]` CSV contract | exact string equality and exact field counts |
| `ResultWriter.NumbersReadBackExactly` | 7 decimal columns (`snr_db`, `ber`, `per`, `per_ci_low`, `per_ci_high`, `goodput_bps`, `spectral_efficiency`) parsed with `std::from_chars` equal the original computed doubles bit for bit for two points | shortest round-trip decimal requirement | `std::bit_cast` equality of the 64-bit patterns |
| `ResultWriter.SameResultsSameBytes` | two writers in different folders given the same three points at the same profile produce byte-identical CSV files | deterministic output, no timestamp/version in CSV | exact string equality |
| `ResultWriter.RunInfo` | `<profile>_run.json` contains `config`, `program_version`, `compiler`, `start_time`, `duration_s`, `frames`, `frames_per_second`; values match the passed start/duration, two points sum to 12 frames and 6 frames/s; `configFromJson` accepts `config` and round-trips to the same JSON | section 5.2 run-info schema | exact key set/values, `EXPECT_DOUBLE_EQ` for 2.0/6.0 |
| `ResultWriter.CreatesTheFolder` | a folder two missing levels deep is created and `<profile>.csv` exists at `csvPath()` | section 5.2 output folder creation | filesystem existence checks |
| `ResultWriter.UnwritableFolderThrows` | `/dev/null/x` raises `std::runtime_error` whose message contains the path | section 5.2 error path | exception type and substring match |
| `ResultWriter.BadProfileNameThrows` | profiles `a/b`, empty, `..`, `.hidden` and `bad name` raise `ConfigError` and do not create the output folder | section 5.2 profile filename validation | exception type only, folder must still be absent |

## 7.4 The 14 CLI tests and their expected exit codes

All are registered in `CMakeLists.txt` using `ofdm_cli_test` and run through `cmake/RunAndCheck.cmake`; most use working directory = source root. The three activity 2.7 run tests use working directory = build root so their result files are written below the build folder, not into the source tree. Test fixtures: `bad_cp_etu.json` is `{ "channel": { "pdp": "ETU" } }`; `unknown_key.json` is `{ "ofdm": { "n_cp_len": 18 } }`; `not_json.json` is `{ "profile": ` (truncated JSON).

| # | CTest name | Definition | Arguments | Expected exit | Checker |
|---|---|---|---|---|---|
| 191 | `cli_describe_default` | `ofdm_cli_test` | `--config configs/default.json --describe` | 0 | stdout exact match with `tests/data/describe_default.txt` |
| 192 | `cli_describe_demo` | `ofdm_cli_test` | `--config configs/demo.json --describe` | 0 | stdout exact match with `tests/data/describe_demo.txt` |
| 193 | `cli_validate_default` | `ofdm_cli_test` | `--config configs/default.json --validate-only` | 0 | stdout matches `^OK: default` |
| 194 | `cli_validate_demo` | `ofdm_cli_test` | `--config configs/demo.json --validate-only` | 0 | stdout matches `^OK: demo` |
| 195 | `cli_reject_bad_cp` | `ofdm_cli_test` | `--config tests/data/bad_cp_etu.json --validate-only` | 1 | stderr matches `configuration error: \[V10\]` |
| 196 | `cli_reject_unknown_key` | `ofdm_cli_test` | `--config tests/data/unknown_key.json --validate-only` | 1 | stderr matches `unknown key 'ofdm\.n_cp_len'` |
| 197 | `cli_reject_not_json` | `ofdm_cli_test` | `--config tests/data/not_json.json --validate-only` | 1 | stderr matches `configuration error` |
| 198 | `cli_usage_no_args` | `ofdm_cli_test` | no args | 2 | stderr matches `--config` |
| 199 | `cli_usage_missing_file` | `ofdm_cli_test` | `--config does/not/exist.json` | 2 | exit code only |
| 200 | `cli_usage_exclusive` | `ofdm_cli_test` | `--config configs/default.json --describe --validate-only` | 2 | exit code only |
| 201 | `cli_help` | `ofdm_cli_test` | `--help` | 0 | stdout matches `--config` |
| 202 | `cli_run_small` | `ofdm_cli_test` | `--config <source>/tests/golden/run/run_demo_16qam_clean.json` from the build directory | 0 | stdout matches `run_demo_16qam_clean\.csv`; writes result files below the build directory |
| 203 | `cli_run_not_available` | `ofdm_cli_test` | `--config <source>/configs/default.json` from the build directory | 1 | stderr matches `channel\.type` |
| 204 | `cli_run_bad_output` | `ofdm_cli_test` | `--config <source>/tests/golden/run/run_bad_output.json` from the build directory | 1 | stderr matches `output error` |

Real outputs from running the CLI for these cases:

```text
$ ./build/release/ofdm_sim --config configs/default.json --validate-only
OK: default
(exit 0)

$ ./build/release/ofdm_sim --config tests/data/bad_cp_etu.json --validate-only
configuration error: [V10] cyclic prefix too short: N_CP = 18 < L - 1 = 19
(exit 1)

$ ./build/release/ofdm_sim --config tests/data/unknown_key.json --validate-only
configuration error: unknown key 'ofdm.n_cp_len'
(exit 1)

$ ./build/release/ofdm_sim --config tests/data/not_json.json --validate-only
configuration error: failed to parse config file 'tests/data/not_json.json': [json.exception.parse_error.101] parse error at line 2, column 1: syntax error while parsing value - unexpected end of input; expected '[', '{', or a literal
(exit 1)

$ ./build/release/ofdm_sim
usage error: --config is required
(exit 2)

$ ./build/release/ofdm_sim --config does/not/exist.json
usage error: --config: File does not exist: does/not/exist.json
(exit 2)

$ ./build/release/ofdm_sim --config configs/default.json --describe --validate-only
usage error: --describe excludes --validate-only
(exit 2)
```

## 7.5 Golden values and golden files

- **Golden files** `tests/data/describe_default.txt` and `describe_demo.txt` contain the exact expected `--describe` output. They were produced from the required formatting and then cross-checked by `Config.DerivedDefault`/`DerivedDemo`: every numeric field in the golden output (e.g. `4.100`, `9.226`, `14.351`, `eta=0.8175`, `rho=0.9523`) corresponds to the derived-component tests with tighter tolerances. `describe_default.txt` line 1–12 and `describe_demo.txt` line 1–12 are fixed text. If formatting changes (width, decimals) tests fail, which is intentional: the CLI output format is part of the interface.
- **Golden numbers in unit tests** are fixed expected values written from the formulas in `02`: e.g. EPA powers (`test_pdp.cpp:31`), PN9 bitstring (`test_frame_layout.cpp:122`), bin indices (`test_frame_layout.cpp:76-107`), derived default/demo counts and metrics (`test_config.cpp:36-68, 96-122`), and `rho` values (`test_pdp.cpp:71-73`). They were computed/verified by `derive`/the implementation and then frozen into tests so future changes must be deliberate.
- **Areas with computed expectations:** derived goodput/SE in `test_config.cpp` are computed in the test from packet counts and `tFrame` (`:64-66`, `:119-121`), rather than pasted decimals; `LinkMetricsAccumulation` uses simple rational expressions. This checks the formula (not just a magic number) while golden numbers pin the end-to-end result.
- **Fixtures:** `bad_cp_etu.json`, `unknown_key.json`, `not_json.json` are minimal negative inputs for CLI error paths; `Config.MissingFileAndMalformedJson` also loads `tests/data/does_not_exist.json` (the file does not exist).

## 7.6 Mutation testing: five deliberate one-line bugs

Mutation testing asks: if a single line is changed to a plausible bug, does a test fail? Below are five one-line mutations reasoned from the actual assertions. They were **not applied to the repository** (the project is read-only for this guide); the failing tests and reasons follow directly from the test bodies.

1. **Drop the unitary scale in the FFT engine.** In `src/dsp/pocketfft_engine.cpp:16`, change `scale_ = 1.0 / std::sqrt(static_cast<double>(n));` to `scale_ = 1.0;` (so both directions are unscaled). `Sizes/FftSizes.RoundTrip/256` fails because forward then inverse multiplies the signal by `N` (output ≈ 256× input, far above `1e-12`); `Sizes/FftSizes.Parseval/256` fails because Parseval energy becomes `N` times larger; `Fft.DeltaTransformsToConstant` fails because the delta transforms to `1` instead of `1/sqrt(64)=0.125`. `Fft.ForwardMatchesDefinition` also fails (missing `1/sqrt(N)` on the reference comparison). This proves the tests pin the unitary convention C2.

2. **Disable the V10 cyclic-prefix check.** In `src/core/config.cpp:286` (the `if (!allowIsi && nCp < dMax)` guard), make the condition false (e.g. `if (false && !allowIsi && nCp < dMax)`). `Rules/ConfigReject.ThrowsWithRuleId/V10_etu_cp` fails because `configFromJson` now accepts ETU with CP=18 instead of throwing `[V10]`. CLI test `cli_reject_bad_cp` also fails: the CLI exits 0 and prints nothing matching `configuration error: [V10]` where exit 1 and that stderr pattern are expected. This proves the rule and its CLI propagation are tested.

3. **Break the PN9 initial state.** In `src/phy/frame_layout.cpp:41`, change `std::vector<int> s(9, 1);` to `std::vector<int> s(9, 0);`. LFSR recurrence XORs zeros and outputs all zeros. `Pn9.GoldenSequence` fails (expected starts `00001111...`; actual is 64 zeros; in fact the expected string starts with four zeros then ones, so it differs at bit 5), `Pn9.PeriodAndWeight` fails (0 ones instead of 256), and `Pilots.GoldenFirstEight` fails because all pilots become `(1+j)/sqrt2` (no negative signs such as the expected third pilot `-(1+j)/sqrt2`). This ties `[PN-1]` to `[PN-2]` pilot generation.

4. **Truncate PDP delays instead of rounding.** In `src/channel/pdp.cpp:52`, replace `static_cast<int>(std::lround(tauS * fsHz))` with `static_cast<int>(tauS * fsHz)`. For EPA at 3.84 MHz, `190 ns → 0.7296` truncates to 0 instead of rounding to 1, so delay 1 disappears and its power merges into delay 0: `Pdp.EpaGolden` fails first on the exact delays check `pdp.delays == {0,1,2}` (actual `{0,2}`) and would also fail the powers. Other PDP goldens with fractional sample delays fail similarly. This shows why convention C9 (`std::lround`) is locked by tests.

5. **Double the CAWGN component variance.** In `include/ofdm/core/rng.hpp:40`, change `const double s = std::sqrt(variance / 2.0);` to `const double s = std::sqrt(variance);`. Each real/imag component then has variance `variance` (total `2*variance`). `Rng.ComplexNoiseStatistics` fails: `meanNorm` is about `0.5` instead of `0.25` (outside 1% of 0.25), `varRe`/`varIm` are about `0.25` instead of `0.125`, and the mean-square/circular-symmetry check is unaffected in expectation but the variance checks fail decisively. Determinism/independence tests still pass because they don't check amplitude, which is why the statistical test exists.

## Tests added in activity 2.8

| Test | What it checks |
|---|---|
| `cli_validate_awgn_qpsk` | `--validate-only` accepts `configs/awgn_qpsk.json` (exit code 0) |
| `cli_validate_awgn_16qam` | `--validate-only` accepts `configs/awgn_16qam.json` (exit code 0) |
| `cli_validate_awgn_64qam` | `--validate-only` accepts `configs/awgn_64qam.json` (exit code 0) |
| `cli_run_progress` | A short run ends with exit code 0 and the progress output shows the SNR in the correct format |
