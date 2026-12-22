# Task: implement activity 2.4 (OFDM receiver and loop-back test)

**Repository:** `~/fara/ofdm-amc` (WSL Ubuntu 24.04, C++20)
**Roadmap:** Phase 2, WBS 2.4, 5 hours, Days 8-9
**Result:** the class `OfdmDemodulator`, the function `extractData`, unit tests with the first complete loop-back from bits to bits (acceptance criterion AC-3 for the ideal channel), and a small program whose output is compared with an independent Python version.

Implement only activity 2.4. Do not start the channel or the noise, estimation, an equaliser, or `runPoint`. The loop-back connects the transmitter directly to the receiver, so no equaliser is needed.

---

## 1. Rules

1. **Do not change any existing public header** in `include/ofdm/`. If the task cannot be done without that, stop and report why.
2. **These files are finished. Do not change them:** everything in `python/ofdmlab/`, all files in `tests/golden/`, and `scripts/compare_2_1.sh` to `compare_2_4.sh`.
3. **Do not open the files in `python/ofdmlab/` before the comparison passes.** Write the C++ code from this document. If a value differs, look for the error in the C++ code first. If you believe that the reference is wrong, stop and report it with your reasoning.
4. Never write an expected value into the code only to make a test pass, and never relax a tolerance.
5. No new library. No memory allocation of your own in `demodulate` and `extractData`.
6. Work on the branch `feat/2.4-ofdm-rx`. Do not merge, tag or push. Do not move existing tags. Do not use `git add -A`.
7. **Every commit must build without warnings and pass its tests**, with warnings as errors.

---

## 2. Before you start

```bash
cd ~/fara/ofdm-amc
git status --short --branch
git log --oneline --decorate -5
ls src/phy/ofdm_modulator.cpp                      # activity 2.3 must be on main
git diff --stat v0.1-plan -- include/ofdm          # the four new headers of 2.1 to 2.3
ls python/ofdmlab/{ofdm_rx,golden_2_4}.py tests/golden/ofdm_rx.json scripts/compare_2_4.sh
```

- The current branch must be `main`, and activity 2.3 must be merged. Otherwise stop and report it.
- Allowed new files: the four of the last command and this file in `docs/plan/`. If anything else is modified or untracked, stop and report the names.

Then:

```bash
git switch -c feat/2.4-ofdm-rx
```

First commit, supplied files unchanged: `test: add Python reference and golden data for activity 2.4`

---

## 3. What to calculate

### 3.1 Receiver: `demodulate` [OFDM-3]

The time signal has `N + N_CP` samples for each OFDM symbol. With the default configuration these are 256 + 18 = 274 samples, and 3836 for the frame.

For OFDM symbol `m`:

1. skip the first `N_CP` samples of its block (the cyclic prefix);
2. apply the forward FFT to the next `N` samples:

   ```
   Y[k] = 1/sqrt(N) * sum over n of y[n] * exp(-j 2 pi k n / N)
   ```

3. write the result to row `m` of the grid: element `(m, k)` is at index `m * N + k`.

- `IFftEngine::forward` already contains the factor `1/sqrt(N)`. Do not scale again.
- The output is the **full** grid. Pilots and null bins are not removed or set to zero, because Phase 3 estimates the channel and the noise from them.
- `N_CP = 0` is allowed.

### 3.2 Taking out the data: `extractData`

This is the reverse of the data part of `buildGrid`. It reads the data symbols OFDM symbol after OFDM symbol, and inside each one in the order of `dataPositions()`. The bin of position `a` is `activeBins()[a]`. With the default configuration the result has 14 * 175 = 2450 values.

### 3.3 Loop-back

```
bits -> map -> buildGrid -> modulate -> demodulate -> extractData -> demapHard -> bits
```

Without noise, every bit must return without an error.

---

## 4. Files and interface

**`include/ofdm/phy/ofdm_demodulator.hpp`**, with `src/phy/ofdm_demodulator.cpp`

```cpp
// OFDM receiver: removal of the cyclic prefix and FFT. Spec: [OFDM-3], [GRID-3].
class OfdmDemodulator final : public IOfdmDemodulator {
public:
    /// Keeps its own copy of the layout and its own FFT engine for layout.nFft().
    explicit OfdmDemodulator(const FrameLayout& layout);

    /// timeSignal: layout.samplesPerFrame() values; grid: nSymbols * nFft values, else std::invalid_argument.
    void demodulate(std::span<const cf64> timeSignal, std::span<cf64> grid) const override;
};

/// Copies the data symbols out of a grid, in the order used by IOfdmModulator::buildGrid.
/// grid: nSymbols * nFft values; dataSyms: layout.dataRePerFrame() values, else std::invalid_argument.
void extractData(const FrameLayout& layout, std::span<const cf64> grid, std::span<cf64> dataSyms);
```

- The object must stay valid when the layout passed to the constructor no longer exists.
- `extractData` is a free function, because the frozen interface `IOfdmDemodulator` does not contain it and the main loop of activity 2.7 needs it.

**`tests/test_ofdm_rx.cpp`**: the unit tests of Section 5.
**`tests/tools/dump_2_4.cpp`**: the comparison program of Section 6.

**CMake.** Add the source file to `ofdm_core` and the test file to `unit_tests`. Add the target `dump_2_4` in the same way as `dump_2_3`. Its output file must be `build/<preset>/dump_2_4`.

---

## 5. Unit tests

Write the tests first and see them fail. Then write the code. Use the two suites `OfdmDemodulator` and `Loopback`.

**`OfdmDemodulator`**

| Test | Expected |
|---|---|
| `ReturnsTheGrid` | transmitter followed by receiver returns the grid, error below `1e-12`, for the default and the demo configuration |
| `SingleTone` | samples `exp(+j 2 pi k n / N) / sqrt(N)` give 1 on bin `k` and 0 on all others, error below `1e-12` |
| `PrefixIsIgnored` | other numbers in all prefix samples give **exactly** the same grid |
| `DelayInsideThePrefix` | the frame delayed by `d` = 1, 10 and 18 samples (zeros in front, the end cut off) gives `Y[k] = X[k] * exp(-j 2 pi k d / N)`, error below `1e-12` |
| `NullBinsAreKept` | a value placed on a null bin of the transmitted grid is returned by the receiver |
| `EnergyIsPreserved` | for random samples, the energy of each grid row equals the energy of its 256 useful samples, relative error below `1e-12` |
| `NoPrefix` | with `N_CP` = 0 the grid returns as well |
| `ExtractDataOrder` | data symbols with the values 1, 2, 3, ... return from `buildGrid` and `extractData` in the same order; pilots do not appear |
| `LayoutMayBeDestroyed` | the object works after the original layout is gone |
| `WrongSizesThrow` | each of the four buffers one value too long or too short raises `std::invalid_argument` |
| `GoldenData` | the entries `raw` of `tests/golden/ofdm_rx.json`: error divided by the largest value below `1e-9`; the entries `frames`: `decided` and the six counters exactly |

The test `DelayInsideThePrefix` shows why the cyclic prefix is needed: a delay of up to 18 samples only turns each bin and causes no interference.

**`Loopback`** (AC-3, ideal channel). Each test sends 1000 frames through the complete chain of Section 3.3, with bits from `BitSource::fillFrame`, and counts with `BitSource::countErrors`.

| Test | Counted bits | Expected |
|---|---|---|
| `Qpsk` | 4,160,000 | 0 bit errors, 0 packet errors, 0 CRC failures |
| `Qam16` | 9,360,000 | the same |
| `Qam64` | 14,560,000 | the same |
| `DemoConfiguration` | 100 frames for each modulation | the same |

With the sanitizers, the three long tests can take about 10 seconds each. This is acceptable. Do not reduce the number of frames.

---

## 6. Comparison program `dump_2_4`

Usage: `dump_2_4 tests/golden/ofdm_rx.json`. It reads the **inputs** from the JSON file, runs the C++ classes, and prints the results to `stdout`.

**Inputs in the file**

| List | Fields to read | Fields that must **not** be read (expected values) |
|---|---|---|
| `raw` | `name`, `n_fft`, `n_active`, `n_cp`, `n_symbols`, `pilot_spacing`, `received` (pairs of real and imaginary part) | `grid` |
| `frames` | `name`, the same five layout values, `modulation`, `seed`, `stream` (unsigned 64-bit), `payload_bits`, `frame_bits`, `strength` | `decided`, `bits`, `bit_errors`, `packets`, `packet_errors`, `crc_failures`, `good_payload_bits` |

**`raw`:** call only `demodulate` with the given signal.

**`frames`:**

1. create the bits with `Rng` and `BitSource::fillFrame`;
2. `map`, `buildGrid`, `modulate`;
3. add a fixed disturbance to **every** time sample `n` = 0, 1, 2, ... of the frame, including the prefix, with `a` = `strength`:

   ```
   real part:       a * ((n*n   mod 101) - 50) / 50
   imaginary part:  a * ((n*n*n mod 103) - 51) / 50
   ```

   Use 64-bit integers for `n*n*n`. Calculate the integer part first, then multiply by `a`, then divide by 50.
4. `demodulate`, `extractData`, `demapHard`, `countErrors`.

The disturbance replaces random noise, so that both programs can add exactly the same values. It belongs only to this program. Do not add it to the library.

**Output.** One value per line, fields separated by one space, line end `\n`, no other text:

```
raw <name> <index m*N+k> <real> <imag>
grid <frame name> <index m*N+k> <real> <imag>
data <frame name> <index> <real> <imag>
bits <frame name> <position of the first bit> <up to 64 decided bits>
count <frame name> bits=<n> bit_errors=<n> packets=<n> packet_errors=<n> crc_failures=<n> good_payload_bits=<n>
```

The `raw` lines come first. Then, for each frame, print all `grid` lines, all `data` lines, all `bits` lines and one `count` line, before the next frame. `grid` is the output of `demodulate`, and `data` the output of `extractData`.

Print decimal numbers with 17 significant digits, for example with `%.17g`.

Exit code 0 on success. On a wrong call or an unreadable file, print a message to `stderr` and return 2.

---

## 7. Checks

```bash
# 1. quick test while working
cmake --preset debug && cmake --build --preset debug
ctest --preset debug -R 'OfdmDemodulator|Loopback' --output-on-failure

# 2. comparison of C++ and Python
scripts/compare_2_4.sh                 # must end with: ALL BLOCKS AGREE (15873 lines compared)
scripts/compare_2_4.sh asan            # the same with the sanitizers
scripts/compare_2_1.sh                 # must still agree: 673 lines
scripts/compare_2_2.sh                 # must still agree: 2337 lines
scripts/compare_2_3.sh                 # must still agree: 12408 lines

# 3. everything, all five presets, warnings as errors
scripts/check_all.sh                   # must end with: ALL GREEN

# 4. nothing frozen or supplied was changed
git diff --stat v0.1-plan -- include/ofdm          # the five new headers of Phase 2 only
git diff --stat main -- include src                # only ofdm_demodulator.hpp and ofdm_demodulator.cpp
git status --short
```

**Check that the comparison can fail.** For a moment, start the FFT window one sample too early (skip `N_CP - 1` samples if `N_CP > 0`), and run `scripts/compare_2_4.sh`. It must report `DIFFERENT` and exit code 1. Undo the change and run it again.

**Notes**

- All existing tests must still pass. The total number of tests grows.
- `verify_phase1.py` reports the new headers as extra. This is expected; do not use it as a check in Phase 2.
- If `scripts/validate_tests.py` requires new tests to be listed in a document, add them there.

---

## 8. Commits

1. `test: add Python reference and golden data for activity 2.4` (supplied files, unchanged)
2. `feat(phy): add OFDM receiver and data extraction [OFDM-3]` (with its tests)
3. `test: add noise-free loop-back from bits to bits (AC-3, ideal channel)`
4. `test: add dump_2_4 for the comparison with Python`

Update `docs/README.md` if it lists documents or source files. The folder `results/` must not be committed.

---

## 9. Finished when

- [ ] the header has exactly the public interface of Section 4 and names its equation tags
- [ ] all tests of Section 5 exist and pass; the loop-back has 0 errors for all modulations
- [ ] `compare_2_4.sh` ends with `ALL BLOCKS AGREE (15873 lines compared)` for `release` and `asan`
- [ ] `compare_2_1.sh`, `compare_2_2.sh` and `compare_2_3.sh` still agree
- [ ] the comparison was shown to fail with a wrong window, and the change was undone
- [ ] `check_all.sh` ends with `ALL GREEN`, with no warning
- [ ] each commit builds with warnings as errors
- [ ] all existing public headers and the supplied files are unchanged

---

## 10. Report to the owner

1. `git log --oneline main..HEAD` and `git status --short`
2. the checklist of Section 9 with yes or no
3. the complete output of `scripts/compare_2_4.sh`
4. the output of `ctest --preset release -R Loopback`
5. the last lines of `check_all.sh` and the new number of tests
6. the output of `git diff --stat v0.1-plan -- include/ofdm`
7. the complete content of `include/ofdm/phy/ofdm_demodulator.hpp` and `src/phy/ofdm_demodulator.cpp`
8. the time needed, and anything that was unclear or different from this document

Then stop. The owner decides about the merge and about activity 2.5.
