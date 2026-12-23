# Task: implement activity 2.5 (AWGN channel, SNR convention, overhead)

**Repository:** `~/fara/ofdm-amc` (WSL Ubuntu 24.04, C++20)
**Roadmap:** Phase 2, WBS 2.5, 4 hours, Day 9
**Result:** the class `AwgnChannel`, tests of the noise power and of the overhead, the first BER points in noise, and a small program whose output is compared with an independent Python version and with theory.

Implement only activity 2.5. Do not start the fading channel (2.6), `runPoint`, result files or sweeps (2.7), the full AWGN validation (2.8), estimation or an equaliser. In AWGN the bits are decided directly after the FFT.

---

## 1. Rules

1. **Do not change any existing public header** in `include/ofdm/`. If the task cannot be done without that, stop and report why.
2. **These files are finished. Do not change them:** everything in `python/ofdmlab/`, all files in `tests/golden/`, and `scripts/compare_2_1.sh` to `compare_2_5.sh`.
3. **Do not open the files in `python/ofdmlab/` before the comparison passes.** Write the C++ code from this document. If a value differs, look for the error in the C++ code first. If you believe that the reference is wrong, stop and report it with your reasoning.
4. Never write an expected value into the code only to make a test pass, and never relax a tolerance. A BER outside its range is an error in the code and not bad luck: do not change the seed to make it pass.
5. No new library. No memory allocation in the functions of `AwgnChannel`.
6. Work on the branch `feat/2.5-awgn`. Do not merge, tag or push. Do not move existing tags. Do not use `git add -A`.
7. **Every commit must build without warnings and pass its tests**, with warnings as errors.
8. When you report, everything must be committed and `git status --short` must be empty.

---

## 2. Before you start

```bash
cd ~/fara/ofdm-amc
git status --short --branch
git log --oneline --decorate -5
ls src/phy/ofdm_demodulator.cpp                    # activity 2.4 must be on main
git diff --stat v0.1-plan -- include/ofdm          # the five new headers of 2.1 to 2.4
ls python/ofdmlab/{awgn,golden_2_5}.py tests/golden/awgn.json scripts/compare_2_5.sh
```

- The current branch must be `main`, and activity 2.4 must be merged. Otherwise stop and report it.
- Allowed new files: the four of the last command and this file in `docs/plan/`. If anything else is modified or untracked, stop and report the names.

Then:

```bash
git switch -c feat/2.5-awgn
```

First commit, supplied files unchanged: `test: add Python reference and golden data for activity 2.5`

---

## 3. What to calculate

### 3.1 AWGN channel [CH-4], [CH-5] with one path

The channel does not change the signal: `y[n] = x[n]` and `H[k] = 1` for every bin. Its delay is 0.

**The noise is not part of the channel object.** The caller adds it to the channel output with `Rng::addCawgn`. `AwgnChannel` draws no random numbers, also not in `advanceFrame`.

### 3.2 SNR convention [SNR-1], C3, C5

The SNR is `Es/N0` on one data subcarrier, and the symbols have the average energy 1. The noise variance of each complex sample is

```
sigma^2 = 10^(-SNR_dB / 10)
```

`conv::noiseVarianceFromSnrDb` calculates it, and `Rng::addCawgn(samples, sigma^2)` gives half of it to the real part and half to the imaginary part. Both exist since Phase 1. Use them and do not write them again.

- The FFT is unitary, so the noise on every bin has the same variance `sigma^2`.
- **Never** calculate the noise from the measured signal power. The time signal has the average power 0.78125, because 56 bins are empty. Using it would shift all curves by 1.07 dB.
- The noise is added to all samples of the frame, including the cyclic prefix.

### 3.3 Order of the random numbers

One generator is used for the whole run. In every frame, in this order:

1. `channel.advanceFrame(rng)` (draws nothing for AWGN)
2. `BitSource::fillFrame(rng, bits)`
3. `rng.addCawgn(received, sigma^2)`

The generator is **not** created again for each frame.

### 3.4 Overhead [MET-2], [MET-3]

Pilots and cyclic prefix leave the share `eta = 175/200 * 256/274 = 0.8175` for data. CRC and padding reduce the goodput further. The overhead does not change the SNR.

Without errors, the default configuration gives:

| Modulation | Goodput | Spectral efficiency |
|---|---|---|
| QPSK | 4.100 Mb/s | 1.367 b/s/Hz |
| 16-QAM | 9.226 Mb/s | 3.075 b/s/Hz |
| 64-QAM | 14.351 Mb/s | 4.784 b/s/Hz |

The functions `derive()` and `LinkMetrics` exist since Phase 1. This activity checks that they agree with real simulated frames.

---

## 4. Files and interface

**`include/ofdm/channel/awgn_channel.hpp`**, with `src/channel/awgn_channel.cpp`

```cpp
// AWGN channel: one path with gain 1 and no delay. The caller adds the noise. Spec: [CH-4], [CH-5], C3.
class AwgnChannel final : public IChannel {
public:
    /// Draws no random numbers.
    void advanceFrame(Rng& rng) override;
    /// Copies x to y. Different sizes raise std::invalid_argument.
    void apply(std::span<const cf64> x, std::span<cf64> y) const override;
    /// Sets every value to 1.
    void frequencyResponse(std::span<cf64> H) const override;
    int maxDelay() const noexcept override;      // 0
};
```

**`tests/test_awgn.cpp`**: the unit tests of Section 5.
**`tests/tools/dump_2_5.cpp`**: the comparison program of Section 6.

**CMake.** Add the source file to `ofdm_core` and the test file to `unit_tests`. Add the target `dump_2_5` in the same way as `dump_2_4`. Its output file must be `build/<preset>/dump_2_5`.

---

## 5. Unit tests

Write the tests first and see them fail. Then write the code. Use the two suites `AwgnChannel` and `Awgn`.

**`AwgnChannel`**

| Test | Expected |
|---|---|
| `OutputEqualsInput` | exactly equal |
| `FrequencyResponseIsOne` | exactly `1 + 0j` on all bins |
| `NoDelay` | `maxDelay()` is 0 |
| `DrawsNoRandomNumbers` | after `advanceFrame`, the generator gives the same bits as an unused one |
| `WrongSizesThrow` | `apply` with different sizes raises `std::invalid_argument` |

**`Awgn`** (default configuration; seeds are your choice, but fixed)

| Test | Expected |
|---|---|
| `NoiseVarianceFormula` | 0, 10, 20 and 3 dB give 1, 0.1, 0.01 and 0.501187 (relative error below `1e-6`) |
| `NoisePowerOnAllBins` | noise only, `sigma^2` = 0.1, 200 frames through `demodulate`: the average of `|W|^2` is `sigma^2` within 2 %, separately for data bins, pilot bins and null bins |
| `NoiseIsSplitEqually` | the same data: real and imaginary part each have the variance `sigma^2 / 2` within 2 %, and the average of real part times imaginary part is below 1 % of `sigma^2` |
| `NoiseDoesNotDependOnTheSignal` | the same generator state gives the same noise for a zero signal and for an OFDM signal (received minus sent), error below `1e-12` |
| `EfficiencyEta` | `derive()` gives 0.8175182481751825 within `1e-12` |
| `GoodputWithoutErrors` | 10 frames without noise: goodput and spectral efficiency from `LinkMetrics` equal `peakGoodputBps` and `peakSe` of `derive()`, relative error below `1e-12`, for all three modulations |
| `SameSeedSameErrors` | two runs with the same seed give the same error counts |
| `BerQpsk8dB` | 200 frames: BER between `5.08e-3` and `7.05e-3` (theory `6.004e-3`) |
| `BerQam16At15dB` | 200 frames: BER between `3.78e-3` and `5.24e-3` (theory `4.465e-3`) |
| `BerQam64At21dB` | 200 frames: BER between `3.57e-3` and `4.88e-3` (theory `4.185e-3`) |
| `GoldenData` | the lists `variances`, `noise`, `overhead` and `frames` of `tests/golden/awgn.json`: numbers within a relative error of `1e-9`, the error counts of every frame exactly |

The ranges of the three BER tests correspond to ±0.2 dB. With 200 frames, the random part is only about 0.02 dB.

---

## 6. Comparison program `dump_2_5`

Usage: `dump_2_5 values tests/golden/awgn.json` or `dump_2_5 ber tests/golden/awgn.json`. It reads the **inputs** from the JSON file, runs the C++ classes, and prints the results to `stdout`.

**Inputs in the file**

| List | Fields to read | Fields that must **not** be read (expected values) |
|---|---|---|
| `variances` | `snr_db` | `variance` |
| `noise` | `name`, `seed`, `stream` (unsigned 64-bit), `skip_bits`, `variance`, `count` | `samples` |
| `overhead` | `name`, `n_fft`, `n_active`, `n_cp`, `n_symbols`, `pilot_spacing`, `spacing_hz`, `payload_bits`; `modulation` of each entry in `results` | `efficiency`, `goodput_bps`, `spectral_efficiency` |
| `frames` | `name`, the five layout values, `modulation`, `seed`, `stream`, `payload_bits`, `frame_bits`, `snr_db`, `frame_count` | `counts` |
| `ber_points` | `modulation`, `snr_db`, `frame_count`, `seed`, `stream` | -- |

(The `variance` in the list `noise` is an input. The one in the list `variances` is an expected value.)

### Mode `values`

- **`variances`:** `conv::noiseVarianceFromSnrDb`.
- **`noise`:** create the generator, draw `skip_bits` bits with **one** call of `Rng::bits`, then call `addCawgn` on `count` zeros with `variance`.
- **`overhead`:** put the values into a `SimConfig` and call `derive()`. For each modulation, send 10 frames **without noise** through the chain, add them to a `LinkMetrics`, and calculate goodput and spectral efficiency with the frame duration and the bandwidth of `derive()`.
- **`frames`:** one generator, `frame_count` frames in a row, each one in the order of Section 3.3, through the complete chain: `fillFrame`, `map`, `buildGrid`, `modulate`, `apply`, `addCawgn`, `demodulate`, `extractData`, `demapHard`, `countErrors`.

Output, fields separated by one space, line end `\n`, no other text:

```
variance <index from 0> <value>
noise <name> <index> <real> <imag>
efficiency <name> <eta>
goodput <name> <modulation> <value in b/s>
spectral <name> <modulation> <value in b/s/Hz>
received <frame name> <index> <real> <imag>
count <frame name> <frame number from 0> bits=<n> bit_errors=<n> packets=<n> packet_errors=<n> crc_failures=<n> good_payload_bits=<n>
```

- The lists appear in the order of the table above.
- For each entry of `overhead`: one `efficiency` line, then the three `goodput` lines, then the three `spectral` lines.
- For each entry of `frames`: the `received` lines contain the output of `extractData` of the **last** frame only. After them, one `count` line for **every** frame.
- `<modulation>` is 4, 16 or 64.

### Mode `ber`

For each entry of `ber_points`, use the default configuration with 1024 payload bits, one generator, and `frame_count` frames as described above. Print one line:

```
ber <modulation> <snr_db> <counted bits> <bit errors>
```

Print decimal numbers with 17 significant digits, for example with `%.17g`.

Exit code 0 on success. On a wrong call or an unreadable file, print a message to `stderr` and return 2.

---

## 7. Checks

```bash
# 1. quick test while working
cmake --preset debug && cmake --build --preset debug
ctest --preset debug -R 'Awgn' --output-on-failure

# 2. comparison of C++ and Python, and BER against theory
scripts/compare_2_5.sh                 # must end with: ACTIVITY 2.5: ALL CHECKS PASSED (8131 lines, 9 BER points)
scripts/compare_2_5.sh asan            # the same with the sanitizers; takes longer
for i in 1 2 3 4; do scripts/compare_2_$i.sh | tail -n 1; done      # 673, 2337, 12408, 15873 lines

# 3. everything, all five presets, warnings as errors
scripts/check_all.sh                   # must end with: ALL GREEN

# 4. nothing frozen or supplied was changed
git diff --stat v0.1-plan -- include/ofdm          # the six new headers of Phase 2 only
git diff --stat main -- include src                # only awgn_channel.hpp and awgn_channel.cpp
git status --short
```

**Check that the comparison can fail.** For a moment, pass `2 * sigma^2` to `addCawgn` in `dump_2_5.cpp`, and run `scripts/compare_2_5.sh`. The noise samples must be `DIFFERENT`, and all nine BER points must be `OUTSIDE` with a shift of about +3 dB. The exit code must be 1. Undo the change and run it again.

**Notes**

- If the BER is shifted by about 3.01 dB, the variance is not split correctly. About 1.07 dB: the noise was calculated from the signal power. About 0.30 dB: the energy of the prefix was included.
- The noise samples can be compared one by one because the Python version follows `std::normal_distribution` of libstdc++, which GCC and Clang both use here.
- All existing tests must still pass. The total number of tests grows.
- If `scripts/validate_tests.py` requires new tests to be listed in a document, add them there.

---

## 8. Commits

1. `test: add Python reference and golden data for activity 2.5` (supplied files, unchanged)
2. `feat(channel): add AWGN channel [CH-4, CH-5]` (with its tests)
3. `test: check noise power, overhead and first AWGN points [SNR-1, MET-2, MET-3]`
4. `test: add dump_2_5 for the comparison with Python`

Update `docs/README.md` if it lists documents or source files. The folder `results/` must not be committed.

---

## 9. Finished when

- [ ] the header has exactly the public interface of Section 4 and names its equation tags
- [ ] all tests of Section 5 exist and pass
- [ ] `compare_2_5.sh` ends with `ACTIVITY 2.5: ALL CHECKS PASSED` for `release` and `asan`
- [ ] `compare_2_1.sh` to `compare_2_4.sh` still agree
- [ ] the comparison was shown to fail with the wrong noise power, and the change was undone
- [ ] `check_all.sh` ends with `ALL GREEN`, with no warning
- [ ] each commit builds with warnings as errors
- [ ] all existing public headers and the supplied files are unchanged
- [ ] everything is committed

---

## 10. Report to the owner

1. `git log --oneline main..HEAD` and `git status --short`
2. the checklist of Section 9 with yes or no
3. the complete output of `scripts/compare_2_5.sh`
4. the output of `ctest --preset release -R Awgn`
5. the last lines of `check_all.sh` and the new number of tests
6. the output of `git diff --stat v0.1-plan -- include/ofdm`
7. the complete content of `include/ofdm/channel/awgn_channel.hpp`, `src/channel/awgn_channel.cpp` and `tests/tools/dump_2_5.cpp`
8. the time needed, and anything that was unclear or different from this document

Then stop. The owner decides about the merge and about activity 2.6.
