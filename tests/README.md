# Tests

272 tests run in every preset: 254 unit tests (GoogleTest) and 18 command-line tests (`cli_*`).

```sh
ctest --preset release                      # all tests
ctest --preset release -R Loopback          # only tests with "Loopback" in the name
python3 scripts/validate_tests.py           # every test is registered and listed in this file
```

| Folder | Contents |
|---|---|
| `tests/*.cpp` | unit tests, one file per block |
| `tests/golden/` | expected values from the Python reference |
| `tests/data/` | wrong configurations and expected command-line output |
| `tests/tools/phase2/` | small programs that write intermediate values for the comparison with Python |
| `tests/tools/phase3/` | small programs that write intermediate values for the comparison with Python |
| `tests/tools/phase4/` | program that measures the time of each part of the simulation |

New tests must be added to this list.


## `test_fft.cpp`

| Test | What it checks |
|---|---|
| `Fft.ForwardMatchesDefinition` | `forward` output at selected bins for `N=64,256` equals direct DFT sum with `1/sqrt(N)` |
| `Fft.InverseMatchesDefinition` | `inverse` output at selected bins for `N=64` equals direct Hermitian sum with `1/sqrt(N)` |
| `Fft.InPlaceIsBitIdentical` | in-place `forward(x,x)` is bit-identical (real and imag) to out-of-place `forward(x,y)` for `N=256` |
| `Fft.CircularConvolutionTheorem` | direct circular convolution of random `x` with 3-tap `h`; verifies `Y[k] == H_plain[k]*X[k]` |
| `Fft.DeltaTransformsToConstant` | unitary FFT of delta at 0 is constant `1/sqrt(64)` |
| `Fft.BadArguments` | `makeFftEngine(1)` and unknown backend throw `ConfigError`; wrong buffer sizes throw `std::invalid_argument` |
| `Sizes/FftSizes.RoundTrip/64` | random signal of size 64 survives forward→inverse with max abs diff `< 1e-12` |
| `Sizes/FftSizes.RoundTrip/100` | same for non-power-of-two `N=100` |
| `Sizes/FftSizes.RoundTrip/256` | same for default FFT size 256 |
| `Sizes/FftSizes.RoundTrip/1024` | same for large `N=1024` |
| `Sizes/FftSizes.Parseval/64` | `\|energy(X)-energy(x)\| <= 1e-12*energy(x)` for `N=64` |
| `Sizes/FftSizes.Parseval/100` | Parseval for `N=100` |
| `Sizes/FftSizes.Parseval/256` | Parseval for `N=256` |
| `Sizes/FftSizes.Parseval/1024` | Parseval for `N=1024` |

## `test_config.cpp`

| Test | What it checks |
|---|---|
| `Config.ShippedConfigsValid` | both `configs/default.json` and `demo.json` load without throwing |
| `Config.Phase3ConfigsValid` | every `configs/phase3/*.json` (17 files) loads without throwing and its `profile` equals the file name without `.json` |
| `Config.Phase4ConfigsValid` | every `configs/phase4/*.json` (10 files) loads without throwing and its `profile` equals the file name without `.json` |
| `Config.Immutability` | `decltype(loadConfig(...))` is exactly `std::shared_ptr<const SimConfig>` at compile time |
| `Config.RoundTrip` | JSON→config→JSON equals the first JSON for default and demo (key-by-key, including numeric types) |
| `Config.DerivedDefault` | all default timing/counts/efficiency/rho/maxDelay and `PerMod` values |
| `Config.DerivedDemo` | demo profile derived values: `F_s=0.96 MHz`, `13/39/12`, `546`, `eta=0.6`, `rho=0.93525...`, 1/2/3 packets, padding 52/104/156 |
| `Config.SnrPoints` | demo sweep `[0,30,3]` has 11 points: first 0, last 30, second 3 |
| `Config.UnknownKey` | adding `ofdm.n_cp_len` raises `ConfigError` containing `"unknown key 'ofdm.n_cp_len'"` |
| `Config.TypeError` | `n_fft` as string `"256"` raises `ConfigError` (nlohmann type error wrapped) |
| `Config.MissingFileAndMalformedJson` | missing file, malformed JSON, and unknown-key fixtures all raise `ConfigError` |
| `Config.AllowIsi` | ETU with `allow_isi: true` does not throw (V10 escape hatch) |
| `Rules/ConfigReject.ThrowsWithRuleId/V1_nfft` | `n_fft=8` must throw with `[V1]` |
| `Rules/ConfigReject.ThrowsWithRuleId/V2_odd` | `n_active_subcarriers=201` (odd) throws `[V2]` |
| `Rules/ConfigReject.ThrowsWithRuleId/V2_large` | `n_active_subcarriers=256` (`> N-2`) throws `[V2]` |
| `Rules/ConfigReject.ThrowsWithRuleId/V3_neg_cp` | `n_cp=-1` throws `[V3]` |
| `Rules/ConfigReject.ThrowsWithRuleId/V4_zero_symbols` | `n_symbols_per_frame=0` throws `[V4]` |
| `Rules/ConfigReject.ThrowsWithRuleId/V5_pilot_spacing` | `pilot_spacing=200` leaves `<2` pilots, throws `[V5]` |
| `Rules/ConfigReject.ThrowsWithRuleId/V6_zero_spacing` | `subcarrier_spacing_hz=0` throws `[V6]` |
| `Rules/ConfigReject.ThrowsWithRuleId/V7_payload` | `payload_bits_per_packet=1001` (not multiple of 8) throws `[V7]` |
| `Rules/ConfigReject.ThrowsWithRuleId/V8_too_big_payload` | payload 8000 does not fit in one QPSK frame, throws `[V8]` |
| `Rules/ConfigReject.ThrowsWithRuleId/V9_pdp` | `pdp="XYZ"` throws `[V9]` |
| `Rules/ConfigReject.ThrowsWithRuleId/V10_etu_cp` | ETU needs `d_max=19 > CP=18`, throws `[V10]` |
| `Rules/ConfigReject.ThrowsWithRuleId/V11_sampling` | EVA + `pilot_spacing=32` violates `32*11>256`, throws `[V11]` |
| `Rules/ConfigReject.ThrowsWithRuleId/V12_equalizer` | `equalizer="magic"` throws `[V12]` |
| `Rules/ConfigReject.ThrowsWithRuleId/V13_target_per` | `target_per=1.5` (outside 0..1) throws `[V13]` |
| `Rules/ConfigReject.ThrowsWithRuleId/V14_snr_order` | `snr_db=[10,0,1]` (stop<start) throws `[V14]` |

## `test_rng.cpp`

| Test | What it checks |
|---|---|
| `Rng.ComplexNoiseStatistics` | 400,000 samples with `variance=0.25`: mean `\|v\|^2 ≈ 0.25`, each component variance `≈ 0.125`, `\|mean(v²)\| < 0.0025` (circular symmetry) |
| `Rng.Determinism` | `drawBits(42,3,256)` twice yields identical bit vectors |
| `Rng.StreamIndependence` | `(42,3)` and `(42,4)` differ |
| `Rng.NoSeedPointCollision` | `(seed=1,stream=1)` differs from `(seed=2,stream=0)` — the `seed+index` collision case |

## `test_frame_layout.cpp`

| Test | What it checks |
|---|---|
| `FrameLayout.DefaultCounts` | default `N=256, K=200, 14 symbols, CP=18`, 25 pilots, 175 data, 56 null, 2450 data RE/frame, 274 samples/symbol, 3836 samples/frame |
| `FrameLayout.DefaultSetsAreDisjointAndComplete` | active+null bins partition `[0,256)` each exactly once; DC 0 never active or logical; pilot+data positions partition `[0,200)` each once; data and null lists sorted |
| `FrameLayout.DefaultGoldenValues` | specific bins: `bins[0..2]=156..158`, `[98]=254`, `[99]=255`, `[100]=1`, `[199]=100`; logical `-100..-1,1..100`; pilots `0,8,...`; first data 1..7,9,10; null bins 0,101..155 |
| `FrameLayout.DemoCounts` | demo `N=64, K=52, Df=4` → 13 pilots, 39 data, 12 null |
| `Pn9.GoldenSequence` | first 64 PN9 bits equal exact 64-char gold string |
| `Pn9.PeriodAndWeight` | first 511 PN9 bits contain exactly 256 ones |
| `Pilots.GoldenFirstEight` | first 8 pilot symbols have specified signs in `real*sqrt2`/`imag*sqrt2`; all 25 pilots have `norm == 1` |

## `test_pdp.cpp`

| Test | What it checks |
|---|---|
| `Pdp.EpaGolden` | EPA at 3.84 MHz: delays `{0,1,2}`, powers `{0.9912052364..., 0.0061222879..., 0.0026724756...}`, sum 1, maxDelay 2 |
| `Pdp.EvaGolden` | EVA delays `{0,1,3,4,7,10}` and six listed powers |
| `Pdp.EtuGolden` | ETU delays `{0,1,2,6,9,19}` and six listed powers |
| `Pdp.ExponentialGolden` | `exponentialPdp(5, 1.5)`: delays `0..4`, five listed powers, sum 1, maxDelay 4 |
| `Bessel.ReferenceValues` | `J0(0)=1`, `J0(2.404825557695773)≈0`, `J0(1)=0.7651976865579666`, `J0(10)=-0.2459357644513483` |
| `Bessel.DopplerCorrelation` | `rhoFromDoppler(5, T_frame)=0.9997537888205759`, `70 Hz→0.9523187909404301`, `300 Hz→0.2917059672777706` |

## `test_workspace.cpp`

| Test | What it checks |
|---|---|
| `Workspace.DefaultLayoutSizes` | default workspace buffer sizes: 14700, 2450, 3584, 3836, 2800, 256 as listed |
| `Workspace.PointersAreStable` | calling each accessor repeatedly returns the same `data()` pointer for all 11 buffers (no reallocation) |

## `test_interfaces.cpp`

| Test | What it checks |
|---|---|
| `Interfaces.AllStubsConstruct` | `StubFft`, `modulationIndex`, `order`, `bitsPerSymbol`, `toString`, CRC check value, noise-variance function return expected values |
| `Interfaces.LinkSimulatorConstructionSucceeds` | valid config + all stub stages constructs `LinkSimulator` without throwing |
| `Interfaces.NullConfigThrows` | `LinkSimulator(nullptr, stages)` throws `std::invalid_argument` |
| `Interfaces.MissingStageThrows` | nulling each of 3 modulators + 8 other stages in turn causes `std::invalid_argument` |
| `Interfaces.FeedbackChannelDelayTwo` | with delay 2, outputs are `QPSK, QPSK, QAM64, QAM16` for inputs `QAM64, QAM16, QPSK, QPSK` |
| `Interfaces.FeedbackChannelDelayZero` | delay 0 returns inputs immediately |
| `Interfaces.LinkMetricsAccumulation` | two frames: `per=0.25`, `ber=8/8320`, `goodputBps(1e-3)=3.072e6` |
| `Interfaces.ModulationIndexRoundTrip` | `modulationIndex` and `modulationFromIndex` are inverses for all three modulations |

## `test_crc16.cpp`

| Test | What it checks |
|---|---|
| `Crc16.CheckValue` | ASCII `"123456789"` as 72 bits gives `kCrcCheck` (`0x29B1`) |
| `Crc16.KnownValues` | 1024 zeros `0xF00A`, 1024 ones `0x1DA3`, `pn9(1024)` `0x1C02` |
| `Crc16.EmptyInput` | empty bit string gives initial register `0xFFFF` |
| `Crc16.AppendedCrcGivesZero` | appended CRC makes `check` true for payload lengths 1, 7, 16, 100, 1024 |
| `Crc16.EverySingleErrorIsDetected` | every single-bit flip in a 1040-bit packet makes `check` false |
| `Crc16.EveryBurstUpTo16BitsIsDetected` | every 2..16-bit burst at every start position, flipping first, last and random interior bits, makes `check` false |
| `Crc16.WriteOrder` | `0x8001` serialises MSB-first as `1`, fourteen `0`s, `1` |
| `Crc16.WrongSizeThrows` | `write` with 15 or 17 output positions throws `std::invalid_argument` |

## `test_bit_source.cpp`

| Test | What it checks |
|---|---|
| `BitSource.PacketsAndPadding` | packet size 1040; table for 4900/9800/14700; same counts as `derive()` for both shipped configs; exact 1040/1039 boundaries |
| `BitSource.FrameHasValidCrcs` | after `fillFrame`, every complete packet passes `Crc16::check` for all three modulations |
| `BitSource.PayloadAndPaddingAreTheRawRandomBits` | payload and padding equal one raw `Rng::bits` call from the same seed/stream; CRC positions may differ |
| `BitSource.RandomStreamPosition` | bits after `fillFrame` match the bits after one raw `Rng::bits` call of the frame length |
| `BitSource.SameSeedSameFrame` | same seed/stream reproduces a frame; another stream gives another frame |
| `BitSource.NoErrors` | identical sent/received frames report zero errors, `bits=4160`, `goodPayloadBits=4096`, modulation preserved |
| `BitSource.PaddingErrorsAreIgnored` | errors only in padding produce no bit or packet errors |
| `BitSource.TwoErrorsInOnePacket` | two errors in one packet: 2 bit errors, 1 packet error, `goodPayloadBits=3072` |
| `BitSource.PacketBorder` | errors at bits 1039 and 1040 produce 2 packet errors |
| `BitSource.ErrorInvisibleToCrc` | flips at 100, 104, 111, 116: 4 bit errors, 1 packet error, 0 CRC failures |
| `BitSource.FrameShorterThanOnePacket` | 1039-bit frame has 0 packets, all counters 0, inputs unchanged |
| `BitSource.WrongSizesThrow` | unequal sent/received sizes and non-positive payload lengths throw `std::invalid_argument` |
| `BitSource.GoldenData` | every `crc`, `packets`, `frames` and `counts` entry in `tests/golden/crc.json` |

## `test_qam.cpp`

| Test | What it checks |
|---|---|
| `QamModulator.Properties` | `modulation()` and `bitsPerSymbol()` for QPSK, 16-QAM and 64-QAM |
| `QamModulator.UnitAverageEnergy` | average of `\|s\|^2` over all `M` constellation points is 1 |
| `QamModulator.LevelTable` | every level in Section 3.1 on the real and imaginary axes |
| `QamModulator.Examples` | the three worked examples `01`, `1011`, `101100` |
| `QamModulator.GrayNeighbours` | nearest pairs of constellation points differ in exactly one bit |
| `QamModulator.AllPointsRoundTrip` | mapping then hard demapping returns the original bits for all `M` points |
| `QamModulator.MillionBitsWithoutNoise` | 1,200,000 random bits map and demap with zero mismatches |
| `QamModulator.DecisionIsNearestPoint` | 100,000 noisy symbols match an exhaustive search over all `M` points |
| `QamModulator.FarOutside` | `±1e6`, `±1e300` and `±inf` select the outer level on each axis |
| `QamModulator.ZeroGivesPositiveLevel` | symbol `0` selects the positive level `+1` on both axes |
| `QamModulator.NotANumber` | NaN on either or both axes gives the lowest level without UB |
| `QamModulator.WrongSizesThrow` | one bit too many or too few throws `std::invalid_argument` in `map` and `demapHard` |
| `QamModulator.EmptyInput` | zero bits and zero symbols are accepted |
| `QamModulator.InvalidModulationThrows` | invalid modulation values (`0, 1, 2, 3, 8, 32`) throw `std::invalid_argument` |
| `QamModulator.GoldenData` | all `constellations`, `frames` and `decisions` entries of `tests/golden/qam.json` |

## `test_ofdm_tx.cpp`

| Test | What it checks |
|---|---|
| `OfdmModulator.GridPlacement` | sequential data values land in the right rows and active bins, and pilot symbols occupy every row, for default and demo layouts |
| `OfdmModulator.NullBinsAreZero` | all `N - K` null bins are exactly zero in every row even after a dirty buffer |
| `OfdmModulator.OldValuesAreErased` | a buffer filled with unrelated values produces the same grid as a clean one |
| `OfdmModulator.SingleBin` | single bin `k=1` gives `exp(j 2 pi n/N)/sqrt(N)` and magnitude `1/16` for `N=256` |
| `OfdmModulator.CyclicPrefix` | each symbol's first `N_CP` samples exactly copy its last `N_CP` useful samples |
| `OfdmModulator.NoPrefix` | with `N_CP=0` output length is `nSymbols * N` and matches useful parts |
| `OfdmModulator.EnergyIsPreserved` | unitary IFFT preserves grid-row energy in every symbol |
| `OfdmModulator.AverageSamplePower` | QPSK useful-sample power equals `K/N = 0.78125` |
| `OfdmModulator.ForwardFftReturnsTheGrid` | forward FFT of useful parts recovers every grid row |
| `OfdmModulator.SymbolsAreIndependent` | changing symbol 5 data changes only samples `5*274` through `6*274-1` |
| `OfdmModulator.LayoutMayBeDestroyed` | modulator still produces identical grid and signal after the original layout object is destroyed |
| `OfdmModulator.WrongSizesThrow` | each of the four buffer arguments one value too short or too long throws `std::invalid_argument` |
| `OfdmModulator.GoldenData` | golden `frames` entries containing `grid`/`time`, plus all `tones` entries |

## `test_ofdm_rx.cpp`

| Test | What it checks |
|---|---|
| `OfdmDemodulator.ReturnsTheGrid` | transmitter followed by receiver returns the original grid for default and demo layouts |
| `OfdmDemodulator.SingleTone` | samples `exp(+j 2 pi k n/N)/sqrt(N)` give 1 on bin `k` and 0 elsewhere for several tones |
| `OfdmDemodulator.PrefixIsIgnored` | corrupting every cyclic-prefix sample leaves the received grid exactly unchanged |
| `OfdmDemodulator.DelayInsideThePrefix` | delays of 1, 10 and 18 samples multiply each grid bin by `exp(-j 2 pi k d/N)` |
| `OfdmDemodulator.NullBinsAreKept` | a value placed on a null bin of the transmitted grid is returned by the receiver |
| `OfdmDemodulator.EnergyIsPreserved` | for random time samples, each grid row's energy equals the energy of its useful samples |
| `OfdmDemodulator.NoPrefix` | with `N_CP=0` the grid is recovered from whole-symbol samples |
| `OfdmDemodulator.ExtractDataOrder` | sequential data values return from `buildGrid` and `extractData` in the same order without pilots |
| `OfdmDemodulator.LayoutMayBeDestroyed` | demodulator still works after the original layout object is destroyed |
| `OfdmDemodulator.WrongSizesThrow` | each of the four buffer arguments one value too short or too long throws `std::invalid_argument` |
| `OfdmDemodulator.GoldenData` | all `raw` and `frames` entries in `tests/golden/ofdm_rx.json` |

## `test_ofdm_rx.cpp` (Loopback)

| Test | What it checks |
|---|---|
| `Loopback.Qpsk` | 1000 default-config frames through the complete bit-to-bit chain: 4,160,000 counted bits |
| `Loopback.Qam16` | 1000 default-config frames: 9,360,000 counted bits |
| `Loopback.Qam64` | 1000 default-config frames: 14,560,000 counted bits |
| `Loopback.DemoConfiguration` | 100 demo-config frames for each of QPSK, 16-QAM and 64-QAM (104,000 / 208,000 / 312,000 counted bits) |

## `test_awgn.cpp` (AwgnChannel)

| Test | What it checks |
|---|---|
| `AwgnChannel.OutputEqualsInput` | `apply` copies every sample of a 300-sample input to the output, replacing old output values |
| `AwgnChannel.FrequencyResponseIsOne` | `frequencyResponse` sets all 256 values to exactly `1 + 0j` |
| `AwgnChannel.NoDelay` | `maxDelay()` is 0 |
| `AwgnChannel.DrawsNoRandomNumbers` | after `advanceFrame`, the generator gives the same 512 bits as an unused generator with the same seed/stream |
| `AwgnChannel.WrongSizesThrow` | `apply` throws `std::invalid_argument` when either input or output differs in size |

## `test_awgn.cpp` (Awgn)

| Test | What it checks |
|---|---|
| `Awgn.NoiseVarianceFormula` | `noiseVarianceFromSnrDb` at 0, 10, 20 and 3 dB gives 1, 0.1, 0.01 and 0.501187 |
| `Awgn.NoisePowerOnAllBins` | 200 noise-only frames with `sigma^2=0.1` through `demodulate`; average `\|W\|^2` on data, pilot and null bins |
| `Awgn.NoiseIsSplitEqually` | same noise data: real and imaginary variances and their covariance on data bins |
| `Awgn.NoiseDoesNotDependOnTheSignal` | same generator state gives the same noise for a zero input and an OFDM signal (`received - sent`) |
| `Awgn.EfficiencyEta` | `derive()` efficiency of the default configuration |
| `Awgn.GoodputWithoutErrors` | 10 noiseless frames for QPSK, 16-QAM and 64-QAM; `LinkMetrics` goodput and spectral efficiency versus `derive()` peaks |
| `Awgn.SameSeedSameErrors` | two 5-frame, 8 dB QPSK runs with the same seed/stream report identical error counters |
| `Awgn.BerQpsk8dB` | 200 default-config frames at 8 dB, QPSK (theory `6.004e-3`) |
| `Awgn.BerQam16At15dB` | 200 default-config frames at 15 dB, 16-QAM (theory `4.465e-3`) |
| `Awgn.BerQam64At21dB` | 200 default-config frames at 21 dB, 64-QAM (theory `4.185e-3`) |
| `Awgn.GoldenData` | lists `variances`, `noise`, `overhead` and `frames` in `tests/golden/awgn.json` |

## `test_tdl.cpp` (TdlChannel)

| Test | What it checks |
|---|---|
| `TdlChannel.ImpulseResponse` | impulse output is nonzero only at the delays of EPA and EVA and nonzero there |
| `TdlChannel.ApplyIsASumOfDelayedCopies` | random input equals the sum `h_l x[n-d_l]` built from the impulse response |
| `TdlChannel.EachFrameStartsEmpty` | two `apply` calls in the same frame with the same input give identical outputs |
| `TdlChannel.FrequencyResponse` | `H[k]` equals `sum h_l exp(-j 2 pi k d_l / N)` from the impulse response for `N = 256` and `64` |
| `TdlChannel.ReceivedGridIsHTimesX` | a full OFDM frame through a noise-free EPA, EVA or EXP channel gives `Y[k] = H[k] X[k]` on every bin and symbol |
| `TdlChannel.MaxDelay` | `maxDelay()` is 2 for EPA and 10 for EVA at 3.84 MHz |
| `TdlChannel.SameNumbersForEveryRho` | three `advanceFrame` calls leave the generator in the same state for `rho = 0, 0.5, 1` |
| `TdlChannel.RhoOneKeepsTheGains` | with `rho = 1` the impulse response is unchanged over 10 frames and is nonzero |
| `TdlChannel.UseBeforeFirstFrameThrows` | `apply` and `frequencyResponse` throw `std::logic_error` before `advanceFrame` |
| `TdlChannel.InvalidArgumentsThrow` | invalid profiles, invalid `rho` values and unequal `apply` sizes throw `std::invalid_argument`; boundary `rho = +-1` is accepted |
| `TdlChannel.GoldenData` | lists `profiles`, `correlations` and `cases` of `tests/golden/channel.json`, including all 5 frames of gains and the last response and counts |

## `test_tdl.cpp` (TdlChannel)

| Test | What it checks |
|---|---|
| `TdlChannel.AverageGain` | EPA and EVA with `rho=0`, 100,000 frames, `N=16`: average `\|H[k]\|^2` over frames for every bin |
| `TdlChannel.PathPowers` | the same frames: average `\|h_l\|^2` of every path |
| `TdlChannel.FirstFrameHasFullPower` | 50,000 new EPA channels with `rho=0.5` and one generator: total power after the first `advanceFrame` |
| `TdlChannel.PowerStaysConstant` | EPA with `rho=0.5`, 100,000 frames: average total power |
| `TdlChannel.Correlation` | EPA at 5, 70 and 300 Hz over 100,000 frames: `sum Re(h[f] conj(h[f-1])) / sum \|h[f-1]\|^2` |

## `test_tdl.cpp` (FadingLoopback)

| Test | What it checks |
|---|---|
| `FadingLoopback.Epa` | 1000 noise-free frames for each modulation through the EPA channel with `rho` from 70 Hz, receiver divides data symbols by the true `H[k]` |
| `FadingLoopback.Eva` | the same for EVA |
| `FadingLoopback.PrefixEqualToTheDelay` | EVA, `N_CP=10` equal to `maxDelay()`, 64-QAM, 1000 frames |
| `FadingLoopback.PrefixTooShort` | EVA, `N_CP=4`, `rho=0`, 64-QAM, 1000 frames |

## `test_run_point.cpp` (RunPoint)

| Test | What it checks |
|---|---|
| `RunPoint.NoNoise` | 300 dB, QPSK/16-QAM/64-QAM, 20 frames: zero bit errors and goodput/spectral efficiency equal the peak values of `derive()` |
| `RunPoint.StopsWhenBothMinimaAreReached` | QPSK at 0 dB (all packets wrong): minima (10 errors, 7 frames) stop at 7 frames with 28 packets; minima (50 errors, 2 frames) stop at 13 frames with 52 packets |
| `RunPoint.StopsAtMaxFrames` | 300 dB with `max_frames=9`: exactly 9 frames and zero bit errors |
| `RunPoint.SameSeedSameResult` | two 20-frame runs at 10 dB with the same seed and point index give equal counters and usage |
| `RunPoint.EveryPointHasItsOwnStream` | point indices 0 and 1 at the same 10 dB SNR give different bit errors |
| `RunPoint.FeedbackDelay` | threshold policy with a cycling QPSK/16-QAM/64-QAM test policy, 9 noise-free frames: delays 1, 2, 3 give usage (4,3,2)/(5,2,2)/(5,2,2) and switches 8/7/6 |
| `RunPoint.FixedModulationAllowsDelayZero` | fixed policy with `feedback_delay_frames=0` runs 10 frames in 16-QAM with no switches |
| `RunPoint.GenieUsesTheChannelOfTheSameFrame` | alternating flat gains 1 and 0.3, 25 dB, margin 3, perfect CSI, 10 frames: `d=0` gives 5 16-QAM and 5 QPSK frames, 9 switches and zero bit errors; `d=1` gives 5/5 frames, 10 switches and more than 100 bit errors |
| `RunPoint.GenieSelectsOncePerFrame` | genie path with a counting policy: `select` is called once per frame with 175 values and before the mapper |
| `RunPoint.FirstFramesUseQpskWithDelayTen` | AWGN at 300 dB with delay 10 over 15 frames: 10 QPSK frames followed by 5 64-QAM frames |
| `RunPoint.NewPointStartsWithQpsk` | two `runPoint` calls on one `LinkSimulator` at high SNR: the first frame of the second call is QPSK again |
| `RunPoint.NewPointResetsThePolicy` | A second point on the same simulator does not remember the modulation of the first point |
| `RunPoint.ReceiverBlocksGetTheRightData` | test stages with `EffectiveSnrEstimator` check every span size and that `yData` contains the received data symbols while `hData` contains the estimate at the data positions, using distinct values per position |

## `test_qam_ber.cpp` (QamBer)

| Test | What it checks |
|---|---|
| `QamBer.ValuesOfTheTable` | `f_M` at 0, 10, 15, 20 and 25 dB equals the five table rows for QPSK, 16-QAM and 64-QAM within relative error `1e-4` |
| `QamBer.Limits` | SNR 0 gives 0.5 within `1e-14` and infinity gives 0 for every modulation |
| `QamBer.FallsWithTheSnr` | strictly smaller at every 0.5 dB step from -30 dB while the BER is above `1e-300` |
| `QamBer.ForwardAndBack` | 0 to 25 dB in 0.25 dB steps: the inverse returns the SNR within `1e-9` dB while the BER is above `1e-300` |
| `QamBer.InverseLimits` | BER 0.6 gives exactly -30 dB and BER 0 gives exactly 50 dB |
| `QamBer.InvalidArgumentsThrow` | negative and NaN arguments throw `std::invalid_argument` in both functions |
| `QamBer.GoldenData` | every `ber` and `inverse` entry of `tests/golden/adaptation.json`: each BER within relative error `1e-9`, SNR within `1e-9` dB |

## `test_effective_snr.cpp` (EffectiveSnr)

| Test | What it checks |
|---|---|
| `EffectiveSnr.EqualValues` | 2450 equal values at 5, 10, 15, 20 and 25 dB return the same SNR within `1e-6` dB |
| `EffectiveSnr.Examples` | half 10 and half 20 dB gives 10.524/11.893/13.981 dB, half 15 and half 25 dB gives 15.181/15.777/17.294 dB within `1e-3` dB |
| `EffectiveSnr.NeverAboveTheAverageSnr` | 200 random sets of 175 exponentially distributed values with mean SNR 0 to 30 dB never exceed the plain average SNR by more than `1e-9` dB |
| `EffectiveSnr.OrderDoesNotMatter` | reversed values give the same result within `1e-9` dB |
| `EffectiveSnr.AlwaysFinite` | all values 0, `1e-30`, `1e30`, or 0 mixed with `1e30`: finite and between -30 and 50 dB |
| `EffectiveSnr.InvalidArgumentsThrow` | empty span, one negative value and one NaN throw `std::invalid_argument` |
| `EffectiveSnr.GoldenData` | every `effective` entry of `tests/golden/adaptation.json` within `1e-9` dB |

## `test_policy.cpp` (Thresholds, ThresholdPolicy, FixedPolicy)

| Test | What it checks |
|---|---|
| `Thresholds.Values` | PER 0.10 and 1040 bits gives 11.4009, 18.2174 and 24.2930 dB within `1e-4` dB; a margin of 3 adds exactly 3 |
| `Thresholds.InvalidArgumentsThrow` | target PER outside (0, 1) or NaN, packet bits below 1, and a non-finite margin throw `std::invalid_argument` |
| `ThresholdPolicy.Example` | the nine-frame table of the specification: every decision exact |
| `ThresholdPolicy.ValueOnTheLimitCounts` | thresholds 14, 21, 27 with hysteresis 1: 22.0 moves up to 16-QAM and 21.0 stays there |
| `ThresholdPolicy.DirectStepTo64Qam` | QPSK moves directly to 64-QAM although 16-QAM is below its condition |
| `ThresholdPolicy.EachModulationUsesItsOwnValue` | only the requested modulation's own value is compared with its threshold |
| `ThresholdPolicy.ResetStartsWithQpsk` | after 64-QAM and `reset()`, a value between the 16-QAM threshold and threshold plus hysteresis gives QPSK |
| `ThresholdPolicy.InvalidArgumentsThrow` | non-finite or non-increasing thresholds and negative or non-finite hysteresis throw `std::invalid_argument` |
| `ThresholdPolicy.GoldenData` | every `policy` entry of `tests/golden/adaptation.json`: every decision exact |
| `FixedPolicy.AlwaysTheSame` | every input, also after `reset()`, returns the configured modulation |

## `test_perfect_csi.cpp` (PerfectCsi)

| Test | What it checks |
|---|---|
| `PerfectCsi.MatchesTheChannel` | EPA, EVA and the exponential profile: `hEst` equals `H[b_a]` exactly for every symbol and active position |
| `PerfectCsi.AwgnIsOne` | every estimate position is exactly `1 + 0j` for the AWGN channel |
| `PerfectCsi.AllSymbolsEqualNewValuesInEveryFrame` | the 14 symbol rows are equal, and `advanceFrame` produces the new channel in the next call |
| `PerfectCsi.ReceivedGridDividedByTheEstimate` | noise-free EPA and EVA frames: `Y / hEst` matches the sent grid on every active position within `1e-10` |
| `PerfectCsi.WrongSizesThrow` | wrong `rxGrid` or `hEst` sizes throw `std::invalid_argument` |
| `PerfectCsi.GoldenData` | every case, frame and position of `tests/golden/perfect_csi.json` within relative error `1e-9` |

## `test_ls_estimator.cpp` (LsPilotEstimator)

| Test | What it checks |
|---|---|
| `LsPilotEstimator.StraightLineIsExact` | pilot values from a straight line over the frequency index `l`: all 200 positions within `1e-12`, including around DC and at the edge |
| `LsPilotEstimator.ConstantChannelIsExact` | a constant channel over all pilots gives the same estimate everywhere within `1e-12` |
| `LsPilotEstimator.ExampleNextToDc` | pilots `1` at position 96 and `1 + 0.9j` at position 104 give `1 + 0.5j` at position 100 within `1e-14` |
| `LsPilotEstimator.ExactAtThePilots` | a noise-free EVA fading frame recovers the true channel at the pilot positions within `1e-10` |
| `LsPilotEstimator.SymbolsAreIndependent` | changing the pilots of symbol 3 changes only row 3 of the estimate |
| `LsPilotEstimator.DataValuesHaveNoInfluence` | changing data bins and null bins leaves the estimate unchanged |
| `LsPilotEstimator.NoiseFactor` | noise of variance 1 over 2000 frames: average `\|hEst\|^2` is 1, 0.5 and 4.28125 at positions 0, 4 and 199 within 5 % |
| `LsPilotEstimator.WrongSizesThrow` | wrong buffer sizes and fewer than two pilots throw `std::invalid_argument` |
| `LsPilotEstimator.GoldenData` | first and last symbol of every frame in `tests/golden/ls_estimation.json` within relative error `1e-9` |

## `test_noise_estimators.cpp` (NullBinNoiseEstimator, GenieNoiseVarianceEstimator)

| Test | What it checks |
|---|---|
| `NullBinNoiseEstimator.NullBinsOnly` | value 2 on every null bin and 100 on every active bin gives an estimate of 4 |
| `NullBinNoiseEstimator.Statistics` | variance 0.1 over 5000 frames: average within 1 % of 0.1 and standard deviation of the ratio between 0.032 and 0.040 |
| `GenieNoiseVarianceEstimator.Genie` | returns its constructor value; negative, NaN and infinite values throw `std::invalid_argument` |
| `NullBinNoiseEstimator.WrongSizesThrow` | wrong grid sizes throw `std::invalid_argument` |

## `test_equalizers.cpp` (ZfEqualizer, Equalizers)

| Test | What it checks |
|---|---|
| `ZfEqualizer.Example` | the worked example: ZF `0.6+0.2j`, MMSE `0.5+0.16667j`, unbiased MMSE `0.6+0.2j`, SNR 5 within `1e-14` |
| `Equalizers.ZfAndUnbiasedMmseGiveIdenticalBits` | 100,000 subcarriers for each modulation at 0, 10, 20 and 30 dB, including 100 tiny channels and one zero channel: ZF and unbiased MMSE give identical bits |
| `Equalizers.QpskIgnoresTheBias` | the same data for QPSK: ZF and plain MMSE give identical bits |
| `Equalizers.PlainMmseChangesTheDecisionsOf16QamAnd64Qam` | the same data at 10 dB: plain MMSE differs from ZF in more than 1000 bits for 16-QAM and 64-QAM |
| `Equalizers.SmallChannelValuesStayFinite` | `H = 1e-8`, `1e-8j`, 0 and `v = 0.1`, `1e-13`, 0: all equalisers give finite outputs and SNR |
| `Equalizers.InvalidArgumentsThrow` | buffer size mismatches, floor <= 0, negative, NaN and infinite noise variance throw `std::invalid_argument` |
| `Equalizers.GoldenData` | every entry of `single_values` and every case/frame noise variance in `tests/golden/equalizers.json` within relative error `1e-9` |

## `test_fading_link.cpp` (FadingLink)

| Test | What it checks |
|---|---|
| `FadingLink.NoErrorsWithoutNoise` | 300 dB, 200 frames, perfect CSI and ZF on EPA and EVA at 70 Hz: zero bit errors for all three modulations |
| `FadingLink.InterpolationErrorOnEva` | 300 dB, 200 frames, LS and 64-QAM with `rho=0`: BER on EVA between `1e-3` and `3e-2`, on EPA below `1e-4` |
| `FadingLink.QpskBerPerfectCsi` | EVA, `rho=0`, 10 dB, 5000 frames: BER `0.043565` within 10 % |
| `FadingLink.QpskBerLs` | the same with LS and null-bin noise variance: BER `0.070713` within 10 % |
| `FadingLink.SameChannelForBothReceivers` | same seed, perfect CSI and LS at 10 and 20 dB: LS has more bit errors |
| `FadingLink.GoldenData` | the six `run_fading_*.json` configurations against `tests/golden/run_fading.json`: counters exact and decimal values within `1e-9` |

## `test_adaptive_link.cpp` (AdaptiveLink)

| Test | What it checks |
|---|---|
| `AdaptiveLink.GoldenData` | the eight `run_adaptive_*.json` configurations against `tests/golden/run_adaptive.json`: counters exact and decimal values within `1e-9` |
| `AdaptiveLink.AwgnUsesTheRightModulation` | AWGN, perfect CSI, margin 3, hysteresis 1, delay 1, 20 frames: 21 dB all QPSK; 23 dB one QPSK frame then 19 16-QAM frames; 29 dB one QPSK frame then 19 64-QAM frames |
| `AdaptiveLink.SameSeedSameResult` | two adaptive EPA runs with the same seed give equal counters, switches and modulation usage |

## `test_monte_carlo_runner.cpp` (MonteCarloRunner)

| Test | What it checks |
|---|---|
| `MonteCarloRunner.GoldenData` | the four configurations of `tests/golden/run_results.json` (`tests/golden/run/<name>.json`): every counter and usage value exact, `snr_db`, `ber`, `per`, `goodput_bps`, `spectral_efficiency` and the two Wilson bounds against the golden file |
| `MonteCarloRunner.OrderDoesNotMatter` | running the points of `run_demo_qpsk.json` in reverse index order gives the same `PointResult` as `run()` |
| `MonteCarloRunner.CallsBackAfterEachPoint` | `run(onPoint)` invokes the callback once per point, in SNR order |
| `MonteCarloRunner.RejectsMissingBlocks` | only `receiver.estimator=lmmse` is rejected with a message naming `receiver.estimator` and `lmmse`; `configs/default.json` and `configs/demo.json` with the threshold policy are accepted |
| `MonteCarloRunner.IndexOutOfRangeThrows` | `runPoint(pointCount())` and a larger index throw `std::out_of_range` |
| `MonteCarloRunner.NullConfigThrows` | a null `ConfigPtr` throws `std::invalid_argument` |

## `test_result_writer.cpp` (ResultWriter)

| Test | What it checks |
|---|---|
| `ResultWriter.Wilson` | 30/1000 gives low/high near 0.021094/0.042504; 0/1000 gives exact low 0 and high near 0.003827; 1000/1000 gives high exactly 1; 0/0 gives 0 and 1; negative errors/trials and errors > trials throw `std::invalid_argument` |
| `ResultWriter.HeaderAndRows` | header line equals the 16-column header, every line has 16 comma-separated fields, line endings are `\n` only, and the file ends with a newline |
| `ResultWriter.NumbersReadBackExactly` | 7 decimal columns (`snr_db`, `ber`, `per`, `per_ci_low`, `per_ci_high`, `goodput_bps`, `spectral_efficiency`) parsed with `std::from_chars` equal the original computed doubles bit for bit for two points |
| `ResultWriter.SameResultsSameBytes` | two writers in different folders given the same three points at the same profile produce byte-identical CSV files |
| `ResultWriter.RunInfo` | `<profile>_run.json` contains `config`, `program_version`, `compiler`, `start_time`, `duration_s`, `frames`, `frames_per_second`; values match the passed start/duration, two points sum to 12 frames and 6 frames/s; `configFromJson` accepts `config` and round-trips to the same JSON |
| `ResultWriter.CreatesTheFolder` | a folder two missing levels deep is created and `<profile>.csv` exists at `csvPath()` |
| `ResultWriter.UnwritableFolderThrows` | `/dev/null/x` raises `std::runtime_error` whose message contains the path |
| `ResultWriter.BadProfileNameThrows` | profiles `a/b`, empty, `..`, `.hidden` and `bad name` raise `ConfigError` and do not create the output folder |

## Command-line tests

| Test | Arguments | Exit code | Also checked |
|---|---|---|---|
| `cli_describe_default` | `--config configs/default.json --describe` | 0 | stdout exact match with `tests/data/describe_default.txt` |
| `cli_describe_demo` | `--config configs/demo.json --describe` | 0 | stdout exact match with `tests/data/describe_demo.txt` |
| `cli_validate_default` | `--config configs/default.json --validate-only` | 0 | stdout matches `^OK: default` |
| `cli_validate_demo` | `--config configs/demo.json --validate-only` | 0 | stdout matches `^OK: demo` |
| `cli_reject_bad_cp` | `--config tests/data/bad_cp_etu.json --validate-only` | 1 | stderr matches `configuration error: \[V10\]` |
| `cli_reject_unknown_key` | `--config tests/data/unknown_key.json --validate-only` | 1 | stderr matches `unknown key 'ofdm\.n_cp_len'` |
| `cli_reject_not_json` | `--config tests/data/not_json.json --validate-only` | 1 | stderr matches `configuration error` |
| `cli_usage_no_args` | no args | 2 | stderr matches `--config` |
| `cli_usage_missing_file` | `--config does/not/exist.json` | 2 | exit code only |
| `cli_usage_exclusive` | `--config configs/default.json --describe --validate-only` | 2 | exit code only |
| `cli_help` | `--help` | 0 | stdout matches `--config` |
| `cli_run_small` | `--config <source>/tests/golden/run/run_demo_16qam_clean.json` from the build directory | 0 | stdout matches `run_demo_16qam_clean\.csv`; writes result files below the build directory |
| `cli_run_not_available` | `--config <source>/tests/golden/run/run_not_available.json` from the build directory | 1 | stderr matches `receiver\.estimator` |
| `cli_run_bad_output` | `--config <source>/tests/golden/run/run_bad_output.json` from the build directory | 1 | stderr matches `output error` |
| `cli_validate_awgn_qpsk` | `--config configs/awgn_qpsk.json --validate-only` | 0 | stdout matches `^OK: awgn_qpsk` |
| `cli_validate_awgn_16qam` | `--config configs/awgn_16qam.json --validate-only` | 0 | stdout matches `^OK: awgn_16qam` |
| `cli_validate_awgn_64qam` | `--config configs/awgn_64qam.json --validate-only` | 0 | stdout matches `^OK: awgn_64qam` |
| `cli_run_progress` | short run | 0 | SNR format of the progress output |
