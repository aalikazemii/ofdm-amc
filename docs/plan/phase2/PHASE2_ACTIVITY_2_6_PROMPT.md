# Task: implement activity 2.6 (fading channel)

**Repository:** `~/fara/ofdm-amc` (WSL Ubuntu 24.04, C++20)
**Roadmap:** Phase 2, WBS 2.6, 8 hours, Days 10-11
**Result:** the class `TdlChannel` (delayed paths with random gains that change from frame to frame), tests of its statistics, a noise-free loop-back through EPA and EVA (acceptance criterion AC-3, fading channel), and a small program whose output is compared with an independent Python version and with theory.

Implement only activity 2.6. Do not start `runPoint`, result files or sweeps (2.7), channel estimation, a perfect-CSI block, or an equaliser. All of these belong to later activities.

---

## 1. Rules

1. **Do not change any existing public header** in `include/ofdm/`. If the task cannot be done without that, stop and report why.
2. **These files are finished. Do not change them:** everything in `python/ofdmlab/`, all files in `tests/golden/`, and `scripts/compare_2_1.sh` to `compare_2_6.sh`.
3. **Do not open the files in `python/ofdmlab/` before the comparison passes.** Write the C++ code from this document. If a value differs, look for the error in the C++ code first. If you believe that the reference is wrong, stop and report it with your reasoning.
4. Never write an expected value into the code only to make a test pass, never relax a tolerance, and never change a seed or a number of frames to make a test pass.
5. No new library. No memory allocation in `advanceFrame`, `apply` and `frequencyResponse`.
6. **No equaliser in the library.** The loop-back test divides by the true `H[k]`. This division exists only in the test code and in `dump_2_6.cpp`.
7. Work on the branch `feat/2.6-tdl`. Do not merge, tag or push. Do not move existing tags. Do not use `git add -A`.
8. **Every commit must build without warnings and pass its tests**, with warnings as errors.
9. When you report, everything must be committed and `git status --short` must be empty.

---

## 2. Before you start

```bash
cd ~/fara/ofdm-amc
git status --short --branch
git log --oneline --decorate -5
ls src/channel/awgn_channel.cpp                    # activity 2.5 must be on main
git diff --stat v0.1-plan -- include/ofdm          # the six new headers of 2.1 to 2.5
ls python/ofdmlab/{tdl,golden_2_6}.py tests/golden/channel.json scripts/compare_2_6.sh
```

- The current branch must be `main`, and activity 2.5 must be merged. Otherwise stop and report it.
- Allowed new files: the four of the last command and this file in `docs/plan/`. If anything else is modified or untracked, stop and report the names.

Then:

```bash
git switch -c feat/2.6-tdl
```

First commit, supplied files unchanged: `test: add Python reference and golden data for activity 2.6`

---

## 3. What to calculate

A profile has paths `l` with delays `d_l` (in samples) and average powers `P_l`. The total power is 1. `samplePdp3gpp`, `exponentialPdp` and `rhoFromDoppler` exist since Phase 1. Use them and do not write them again.

### 3.1 Path gains [CH-3]

The gains `h_l` are complex and constant during one frame.

- **First call of `advanceFrame`:** `h_l = v_l`.
- **Every later call:** `h_l = rho * h_l + sqrt(1 - rho^2) * v_l`.

`v_l` is a new complex Gaussian number with variance `P_l`: its real and its imaginary part each have the variance `P_l / 2`.

**Order of the random numbers (part of the definition):** path after path in the order of the delays, and for each path the real part before the imaginary part. `Rng::addCawgn` with one zero sample and the variance `P_l` draws exactly this. The numbers are drawn in **every** call and for every `rho`, also for `rho = 1`, so that the random numbers that follow do not depend on `rho`.

The first call must not use the `rho` formula. It would start with too little power.

### 3.2 Output signal [CH-4]

```
y[n] = sum over l of h_l * x[n - d_l],     x[n] = 0 for n < 0
```

Each frame starts with an empty channel. The output has the same length as the input, and the samples after the end of the frame are dropped. No noise is added here.

### 3.3 Frequency response [CH-5]

```
H[k] = sum over l of h_l * exp(-j 2 pi k d_l / N),     k = 0 ... N-1
```

`N` is the size of the span passed to the function. There is **no** factor `1/sqrt(N)`. Do not use the FFT engine here: its scaling would give a wrong result. Use `(k * d_l) mod N` in the exponent.

### 3.4 What must follow from this

If the cyclic prefix is at least as long as the largest delay, then without noise **every bin** of the received grid is

```
Y[k] = H[k] * X[k]
```

---

## 4. Files and interface

**`include/ofdm/channel/tdl_channel.hpp`**, with `src/channel/tdl_channel.cpp`

```cpp
// Fading channel with delayed paths, constant during a frame. Spec: [CH-3], [CH-4], [CH-5].
class TdlChannel final : public IChannel {
public:
    /// rho: correlation of the gains from one frame to the next, -1 <= rho <= 1.
    /// Raises std::invalid_argument for an invalid profile or rho.
    TdlChannel(const PowerDelayProfile& profile, double rho);

    /// The first call draws the gains of frame 0, every later call applies [CH-3].
    void advanceFrame(Rng& rng) override;
    /// Different sizes raise std::invalid_argument.
    void apply(std::span<const cf64> x, std::span<cf64> y) const override;
    void frequencyResponse(std::span<cf64> H) const override;
    int maxDelay() const noexcept override;
};
```

- `apply` and `frequencyResponse` raise `std::logic_error` if `advanceFrame` was never called.
- The profile is invalid if it is empty, if the numbers of delays and powers differ, if a delay is negative or not larger than the one before it, if a power is negative, or if the powers do not add up to 1 within `1e-9`. A `rho` that is NaN is invalid.
- There is no function to read or set the gains. A test gets them from the **impulse response**: the input `1, 0, 0, ...` of length `maxDelay() + 1` gives `y[d_l] = h_l`.

**`tests/test_tdl.cpp`**: the unit tests of Section 5.
**`tests/tools/dump_2_6.cpp`**: the comparison program of Section 6.

**CMake.** Add the source file to `ofdm_core` and the test file to `unit_tests`. Add the target `dump_2_6` in the same way as `dump_2_5`. Its output file must be `build/<preset>/dump_2_6`.

---

## 5. Unit tests

Write the tests first and see them fail. Then write the code. Use the two suites `TdlChannel` and `FadingLoopback`. All seeds are your choice, but fixed.

**`TdlChannel`: calculation**

| Test | Expected |
|---|---|
| `ImpulseResponse` | the output of an impulse is not zero only at the delays of the profile (EPA, EVA) |
| `ApplyIsASumOfDelayedCopies` | random input: the output equals the sum of Section 3.2, calculated in the test from the impulse response, error below `1e-12` |
| `EachFrameStartsEmpty` | two calls of `apply` in the same frame with the same input give exactly the same output |
| `FrequencyResponse` | equals the sum of Section 3.3, calculated in the test from the impulse response, error below `1e-12`, for `N` = 256 and 64 |
| `ReceivedGridIsHTimesX` | OFDM frame through the channel without noise: `Y[k] = H[k] X[k]` on all bins and all symbols, error below `1e-10`, for EPA, EVA and the exponential profile (5 paths, decay 1.5) |
| `MaxDelay` | 2 for EPA, 10 for EVA at 3.84 MHz |
| `SameNumbersForEveryRho` | after three calls of `advanceFrame`, the generator is in the same state for `rho` = 0, 0.5 and 1 |
| `RhoOneKeepsTheGains` | with `rho` = 1, the impulse response never changes and is not zero |
| `UseBeforeFirstFrameThrows` | `std::logic_error` |
| `InvalidArgumentsThrow` | each case of Section 4, and different sizes in `apply` |
| `GoldenData` | the lists `profiles`, `correlations` and `cases` of `tests/golden/channel.json`: numbers within a relative error of `1e-9`, the error counts exactly |

**`TdlChannel`: statistics**

| Test | Expected |
|---|---|
| `AverageGain` | EPA and EVA, `rho` = 0, 100,000 frames: the average of `|H[k]|^2` is 1 within 2 % on every bin. Use a response with `N` = 16, which keeps the test fast |
| `PathPowers` | the same frames: average of `|h_l|^2` equal to `P_l` within 5 % for every path |
| `FirstFrameHasFullPower` | 50,000 new channel objects with `rho` = 0.5 and one common generator: after one call of `advanceFrame`, the average total power is 1 within 2 % |
| `PowerStaysConstant` | `rho` = 0.5, 100,000 frames: average total power 1 within 3 % |
| `Correlation` | EPA at 5, 70 and 300 Hz (default frame duration), 100,000 frames: `sum of Re(h[f] conj(h[f-1])) / sum of |h[f-1]|^2`, over all paths and frames, equals `rho` within 0.02 |

`AverageGain` uses `rho` = 0 on purpose: with `rho` = 0.95 neighbouring frames are almost equal, and a reliable result would need about 461,000 frames.

**`FadingLoopback`** (AC-3). Bits from `BitSource`, complete chain through the channel **without noise**. After `extractData`, the test divides each data symbol by the true `H[k]` of its bin, then `demapHard` and `countErrors`.

| Test | Expected |
|---|---|
| `Epa` | 1000 frames for each modulation, `rho` from 70 Hz: 0 bit errors, 0 packet errors |
| `Eva` | the same |
| `PrefixEqualToTheDelay` | EVA, `N_CP` = 10, 64-QAM, 1000 frames: 0 bit errors |
| `PrefixTooShort` | EVA, `N_CP` = 4, `rho` = 0, 64-QAM, 1000 frames: BER between `1e-3` and `1e-2` |

`PrefixTooShort` shows that the cyclic prefix is really needed. Create the `FrameLayout` directly from `OfdmParams`; the configuration rule V10 is not involved.

With the sanitizers these tests can take about a minute in total. This is acceptable. Do not reduce the number of frames.

---

## 6. Comparison program `dump_2_6`

Usage: `dump_2_6 values tests/golden/channel.json` or `dump_2_6 stats tests/golden/channel.json`.

**Inputs in the file**

| List | Fields to read | Fields that must **not** be read (expected values) |
|---|---|---|
| `profiles` | `name` | `delays`, `powers` |
| `correlations` | `doppler_hz`, `frame_time_s` | `rho` |
| `cases` | `name`, `profile`, `rho`, `n_fft`, `n_active`, `n_cp`, `n_symbols`, `pilot_spacing`, `modulation`, `seed`, `stream` (unsigned 64-bit), `payload_bits`, `frame_bits`, `frame_count` | `gains`, `response`, `counts` |

(The `rho` in the list `cases` is an input. The one in the list `correlations` is an expected value.)

The profile names `EPA`, `EVA` and `ETU` mean `samplePdp3gpp(name, 3.84e6)`, and `EXP` means `exponentialPdp(5, 1.5)`, in all lists.

### Mode `values`

- **`profiles`** and **`correlations`:** call the functions of Phase 1.
- **`cases`:** one generator and one channel object for the whole case. In each of the `frame_count` frames, in this order: `advanceFrame`, `fillFrame`, then the chain `map`, `buildGrid`, `modulate`, `apply`. No noise. In the last frame also `demodulate`, `extractData`, division by `H[k]`, `demapHard`, `countErrors`.

Output, fields separated by one space, line end `\n`, no other text:

```
profile <name> <delay> <power>
rho <index from 0> <value>
gain <case name> <frame from 0> <delay> <real> <imag>
response <case name> <k> <real> <imag>
output <case name> <index> <real> <imag>
count <case name> bits=<n> bit_errors=<n> packets=<n> packet_errors=<n> crc_failures=<n> good_payload_bits=<n>
```

For each case: the `gain` lines of **all** frames (from the impulse response), then `response` (all `n_fft` bins), `output` (the output of `apply`) and `count` of the **last** frame.

### Mode `stats`

Print one line `stat <name> <value>` for each quantity, in any order. The base seed is 20261215 everywhere.

| Name | Setting | Value |
|---|---|---|
| `EPA_gain_low`, `EPA_gain_high` | EPA, `rho` = 0, stream 200, 100,000 frames, `N` = 256 | the average of `|H[k]|^2` over all frames for each bin; print the lowest and the highest of the 256 averages |
| `EPA_power_<d>` | the same frames | average of `|h|^2` of the path with delay `d`; names `EPA_power_0`, `_1`, `_2` |
| `EVA_gain_low`, `EVA_gain_high` | EVA, stream 201, otherwise the same | the same |
| `EVA_power_<d>` | the same frames | names `EVA_power_0`, `_1`, `_3`, `_4`, `_7`, `_10` |
| `rho_5Hz`, `rho_70Hz`, `rho_300Hz` | EPA, `rho` from `rhoFromDoppler` with the default frame duration, streams 210, 211, 212, 100,000 frames | the correlation defined in the test `Correlation` |
| `rho2_70Hz` | the same frames as `rho_70Hz` | the same formula with a distance of two frames |
| `ber_cp18`, `ber_cp10`, `ber_cp4` | EVA, `rho` = 0, 64-QAM, `N_CP` = 18, 10, 4, streams 220, 221, 222, 1000 frames, no noise | BER of the loop-back with division by `H[k]` |

Print decimal numbers with 17 significant digits, for example with `%.17g`.

Exit code 0 on success. On a wrong call or an unreadable file, print a message to `stderr` and return 2.

---

## 7. Checks

```bash
# 1. quick test while working
cmake --preset debug && cmake --build --preset debug
ctest --preset debug -R 'TdlChannel|FadingLoopback' --output-on-failure

# 2. comparison of C++ and Python, and statistics against theory
scripts/compare_2_6.sh                 # must end with: ACTIVITY 2.6: ALL CHECKS PASSED (9465 lines, 20 statistics)
scripts/compare_2_6.sh asan            # the same with the sanitizers; can take one to two minutes
for i in 1 2 3 4; do scripts/compare_2_$i.sh | tail -n 1; done      # 673, 2337, 12408, 15873 lines
scripts/compare_2_5.sh | tail -n 1     # ACTIVITY 2.5: ALL CHECKS PASSED

# 3. everything, all five presets, warnings as errors
scripts/check_all.sh                   # must end with: ALL GREEN

# 4. nothing frozen or supplied was changed
git diff --stat v0.1-plan -- include/ofdm          # the seven new headers of Phase 2 only
git diff --stat main -- include src                # only tdl_channel.hpp and tdl_channel.cpp
git status --short
```

**Check that the comparison can fail.** For a moment, apply the `rho` formula also in the first call, and run `scripts/compare_2_6.sh`. "Path gains" must be `DIFFERENT` and the exit code must be 1. Undo the change and run it again.

**Notes**

- If only the first frame of `gain` agrees, the formula for the later frames is wrong. If no frame agrees, check the order of the random numbers.
- If `gain` agrees but `response` differs, check the sign of the exponent and that there is no scaling.
- All existing tests must still pass. The total number of tests grows.
- If `scripts/validate_tests.py` requires new tests to be listed in a document, add them there.

---

## 8. Commits

1. `test: add Python reference and golden data for activity 2.6` (supplied files, unchanged)
2. `feat(channel): add fading channel [CH-3, CH-4, CH-5]` (with the calculation tests)
3. `test: check channel statistics and noise-free fading loop-back (AC-3)`
4. `test: add dump_2_6 for the comparison with Python`

Update `docs/README.md` if it lists documents or source files. The folder `results/` must not be committed.

---

## 9. Finished when

- [ ] the header has exactly the public interface of Section 4 and names its equation tags
- [ ] all tests of Section 5 exist and pass
- [ ] `compare_2_6.sh` ends with `ACTIVITY 2.6: ALL CHECKS PASSED` for `release` and `asan`
- [ ] `compare_2_1.sh` to `compare_2_5.sh` still agree
- [ ] the comparison was shown to fail with a wrong first frame, and the change was undone
- [ ] no division by `H[k]` exists in `src/` or `include/`
- [ ] `check_all.sh` ends with `ALL GREEN`, with no warning
- [ ] each commit builds with warnings as errors
- [ ] all existing public headers and the supplied files are unchanged
- [ ] everything is committed

---

## 10. Report to the owner

1. `git log --oneline main..HEAD` and `git status --short`
2. the checklist of Section 9 with yes or no
3. the complete output of `scripts/compare_2_6.sh`
4. the output of `ctest --preset release -R 'TdlChannel|FadingLoopback'`
5. the last lines of `check_all.sh` and the new number of tests
6. the output of `git diff --stat v0.1-plan -- include/ofdm`
7. the complete content of `include/ofdm/channel/tdl_channel.hpp`, `src/channel/tdl_channel.cpp` and `tests/tools/dump_2_6.cpp`
8. the time needed, and anything that was unclear or different from this document

Then stop. The owner decides about the merge and about activity 2.7.
