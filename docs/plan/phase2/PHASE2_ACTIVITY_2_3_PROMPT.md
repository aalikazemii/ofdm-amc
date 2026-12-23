# Task: implement activity 2.3 (OFDM transmitter)

**Repository:** `~/fara/ofdm-amc` (WSL Ubuntu 24.04, C++20)
**Roadmap:** Phase 2, WBS 2.3, 7 hours, Days 7-8
**Result:** the class `OfdmModulator` (resource grid, pilots, IFFT, cyclic prefix), its unit tests, and a small program whose output is compared with an independent Python version.

Implement only activity 2.3. The OFDM receiver is activity 2.4. Do not start it, and do not start the channel, estimation or an equaliser.

---

## 1. Rules

1. **Do not change any existing public header** in `include/ofdm/`. If the task cannot be done without that, stop and report why.
2. **These files are finished. Do not change them:** everything in `python/ofdmlab/`, all files in `tests/golden/`, and `scripts/compare_2_1.sh`, `compare_2_2.sh`, `compare_2_3.sh`.
3. **Do not open the files in `python/ofdmlab/` before the comparison passes.** Write the C++ code from this document. If a value differs, look for the error in the C++ code first. If you believe that the reference is wrong, stop and report it with your reasoning.
4. Never write an expected value into the code only to make a test pass, and never relax a tolerance.
5. No new library. No memory allocation of your own in `buildGrid` and `modulate`. (PocketFFT may use its own internal memory.)
6. Work on the branch `feat/2.3-ofdm-tx`. Do not merge, tag or push. Do not move existing tags. Do not use `git add -A`.
7. **Every commit must build without warnings and pass its tests**, with warnings as errors.

---

## 2. Before you start

```bash
cd ~/fara/ofdm-amc
git status --short --branch
git log --oneline --decorate -5
ls src/phy/qam_modulator.cpp                       # activity 2.2 must be on main
git diff --stat v0.1-plan -- include/ofdm          # crc16.hpp, bit_source.hpp, qam_modulator.hpp
ls python/ofdmlab/{ofdm_tx,golden_2_3}.py tests/golden/ofdm_tx.json scripts/compare_2_3.sh
```

- The current branch must be `main`, and activity 2.2 must be merged. Otherwise stop and report it.
- Allowed new files: the four of the last command and this file in `docs/plan/`. If anything else is modified or untracked, stop and report the names.

Then:

```bash
git switch -c feat/2.3-ofdm-tx
```

First commit, supplied files unchanged: `test: add Python reference and golden data for activity 2.3`

---

## 3. What to calculate

The default configuration has `N` = 256 bins, `K` = 200 active subcarriers, a cyclic prefix of 18 samples and 14 OFDM symbols per frame.

### 3.1 Resource grid: `buildGrid` [GRID-3]

The grid has one row of `N` values for each OFDM symbol. Element `(m, k)`, symbol `m` and bin `k`, is at index `m * N + k`.

1. Set the **whole** grid to zero. The buffer still contains the previous frame, and the null bins must be exactly 0.
2. Write the data symbols: OFDM symbol after OFDM symbol, and inside each one in the order of `dataPositions()`. With the default configuration, each OFDM symbol takes the next 175 values.
3. Write the pilots into every OFDM symbol. The values `pilotSymbols()` are the same in each of them.

`dataPositions()` and `pilotPositions()` contain **active positions** (0 ... K-1), not bins. The bin of position `a` is `activeBins()[a]`. For example, position 0 is bin 156, position 99 is bin 255, position 100 is bin 1, and position 199 is bin 100.

`FrameLayout` already contains all positions and pilots. Do not calculate them again.

### 3.2 IFFT and cyclic prefix: `modulate` [OFDM-1], [OFDM-2]

For each OFDM symbol:

1. apply the inverse FFT to its row:

   ```
   x[n] = 1/sqrt(N) * sum over k of X[k] * exp(+j 2 pi k n / N)
   ```

2. write `x` as the useful part, and copy its **last** `N_CP` samples in front of it.

The output of symbol `m` starts at index `m * (N + N_CP)`. The first `N_CP` samples are the prefix. The default frame has `14 * 274 = 3836` samples.

- `IFftEngine::inverse` already contains the factor `1/sqrt(N)`. Do not scale again.
- The IFFT can write directly into the useful part of the output, so no extra buffer is needed.
- `N_CP = 0` is allowed. Then there is no prefix.
- The bins are used as they are. Do not apply an FFT shift.

**Expected signal power.** Each active bin has the average energy 1 and 56 bins are empty. The average power of a useful sample is therefore `K/N = 200/256 = 0.78125` and not 1. This is correct and must not be "repaired".

---

## 4. Files and interface

**`include/ofdm/phy/ofdm_modulator.hpp`**, with `src/phy/ofdm_modulator.cpp`

```cpp
// OFDM transmitter: resource grid, IFFT and cyclic prefix. Spec: [GRID-3], [OFDM-1], [OFDM-2].
class OfdmModulator final : public IOfdmModulator {
public:
    /// Keeps its own copy of the layout and its own FFT engine for layout.nFft().
    explicit OfdmModulator(const FrameLayout& layout);

    /// dataSyms: layout.dataRePerFrame() values; grid: nSymbols * nFft values, else std::invalid_argument.
    void buildGrid(std::span<const cf64> dataSyms, std::span<cf64> grid) const override;
    /// grid: nSymbols * nFft values; timeSignal: layout.samplesPerFrame() values, else std::invalid_argument.
    void modulate(std::span<const cf64> grid, std::span<cf64> timeSignal) const override;
};
```

- The object must stay valid when the layout passed to the constructor no longer exists.
- Create the engine with `makeFftEngine`. Do not include PocketFFT here.
- `modulate` transforms any grid, also one that was not made by `buildGrid`.
- Private members are your choice. The receiver of activity 2.4 will get its own header.

**`tests/test_ofdm_tx.cpp`**: the unit tests of Section 5.
**`tests/tools/dump_2_3.cpp`**: the comparison program of Section 6.

**CMake.** Add the source file to `ofdm_core` and the test file to `unit_tests`. Add the target `dump_2_3` in the same way as `dump_2_2`. Its output file must be `build/<preset>/dump_2_3`.

---

## 5. Unit tests

Write the tests first and see them fail. Then write the code. The test suite is named `OfdmModulator`. If a test is parameterised, this word must stay part of the test name.

| Test | Expected |
|---|---|
| `GridPlacement` | data symbols with the values 1, 2, 3, ...: each one is found in the right row and bin, and the pilots are found in all rows, for the default and the demo configuration |
| `NullBinsAreZero` | all null bins are exactly 0 |
| `OldValuesAreErased` | a buffer filled with other numbers gives the same grid as an empty one |
| `SingleBin` | only bin `k` = 1: `x[n] = exp(j 2 pi k n / N) / sqrt(N)` within `1e-15`; every sample has the magnitude 1/16 for `N` = 256 |
| `CyclicPrefix` | the first `N_CP` samples of every OFDM symbol are **exactly** equal to its last `N_CP` samples |
| `NoPrefix` | with `N_CP` = 0, the output has `nSymbols * N` samples and equals the useful parts |
| `EnergyIsPreserved` | in every OFDM symbol, the energy of the useful samples equals the energy of the grid row, relative error below `1e-12` |
| `AverageSamplePower` | QPSK data: the average power of the useful samples is `K/N = 0.78125` within `1e-12` |
| `ForwardFftReturnsTheGrid` | `IFftEngine::forward` of the useful part returns the grid row, error below `1e-12` |
| `SymbolsAreIndependent` | changing the data of OFDM symbol 5 changes only samples `5 * 274` to `6 * 274 - 1` |
| `LayoutMayBeDestroyed` | the object works after the original layout is gone |
| `WrongSizesThrow` | each of the four buffers one value too long or too short raises `std::invalid_argument` |
| `GoldenData` | the entries of `tests/golden/ofdm_tx.json` that contain `grid` and `time`, and all `tones`; largest error divided by the largest value below `1e-9` |

Find the golden file with the compile definition `OFDM_SOURCE_DIR`.

---

## 6. Comparison program `dump_2_3`

Usage: `dump_2_3 tests/golden/ofdm_tx.json`. It reads the **inputs** from the JSON file, runs the C++ classes, and prints the results to `stdout`.

**Inputs in the file**

| List | Fields to read | Fields that must **not** be read (expected values) |
|---|---|---|
| `frames` | `name`, `n_fft`, `n_active`, `n_cp`, `n_symbols`, `pilot_spacing`, `modulation`, `seed`, `stream` (unsigned 64-bit), `payload_bits`, `frame_bits` | `grid`, `time` (present in some entries only) |
| `tones` | `bin`, `n_fft`, `n_active`, `n_cp`, `n_symbols`, `pilot_spacing` | `time` |

Fill an `OfdmParams` with the five layout values and create a `FrameLayout` from it. The subcarrier spacing keeps its default.

- **`frames`:** create the bits with `Rng` and `BitSource::fillFrame` (activity 2.1), map them with `QamModulator` (activity 2.2), then call `buildGrid` and `modulate`.
- **`tones`:** create a grid of zeros, set the given bin to `1 + 0j`, and call only `modulate`.

**Output.** One value per line, fields separated by one space, line end `\n`, no other text:

```
grid <frame name> <index m*N+k> <real> <imag>
time <frame name> <index> <real> <imag>
energy <frame name> <OFDM symbol> <energy of the grid row> <energy of the useful samples>
tone <bin> <index> <real> <imag>
```

For each frame, print all `grid` lines, then all `time` lines, then all `energy` lines, before the next frame. The `tone` lines come last. Energy is the sum of `|x|^2`.

Print decimal numbers with 17 significant digits, for example with `%.17g`. The comparison allows a relative error of `1e-9`.

Exit code 0 on success. On a wrong call or an unreadable file, print a message to `stderr` and return 2.

---

## 7. Checks

```bash
# 1. quick test while working
cmake --preset debug && cmake --build --preset debug
ctest --preset debug -R OfdmModulator --output-on-failure

# 2. comparison of C++ and Python
scripts/compare_2_3.sh                 # must end with: ALL BLOCKS AGREE (12408 lines compared)
scripts/compare_2_3.sh asan            # the same with the sanitizers
scripts/compare_2_1.sh                 # must still agree: 673 lines
scripts/compare_2_2.sh                 # must still agree: 2337 lines

# 3. everything, all five presets, warnings as errors
scripts/check_all.sh                   # must end with: ALL GREEN

# 4. nothing frozen or supplied was changed
git diff --stat v0.1-plan -- include/ofdm          # the four new headers of Phase 2 only
git diff --stat main -- include src/phy/crc16.cpp src/phy/bit_source.cpp src/phy/qam_modulator.cpp
git status --short
```

The second `git diff` must show only the new header `ofdm_modulator.hpp`.

**Check that the comparison can fail.** For a moment, copy the first instead of the last samples of the useful part into the prefix, and run `scripts/compare_2_3.sh`. It must report `DIFFERENT` for "Time signal with prefix" and exit code 1. Undo the change and run it again.

**Notes**

- All existing tests must still pass. The total number of tests grows.
- `verify_phase1.py` reports the new headers as extra. This is expected; do not use it as a check in Phase 2.
- If `scripts/validate_tests.py` requires new tests to be listed in a document, add them there.

---

## 8. Commits

1. `test: add Python reference and golden data for activity 2.3` (supplied files, unchanged)
2. `feat(phy): add OFDM transmitter [GRID-3, OFDM-1, OFDM-2]` (with its tests)
3. `test: add dump_2_3 for the comparison with Python`

Update `docs/README.md` if it lists documents or source files. The folder `results/` must not be committed.

---

## 9. Finished when

- [ ] the header has exactly the public interface of Section 4 and names its equation tags
- [ ] all tests of Section 5 exist and pass
- [ ] `compare_2_3.sh` ends with `ALL BLOCKS AGREE (12408 lines compared)` for `release` and `asan`
- [ ] `compare_2_1.sh` and `compare_2_2.sh` still agree
- [ ] the comparison was shown to fail with a wrong prefix, and the change was undone
- [ ] `check_all.sh` ends with `ALL GREEN`, with no warning
- [ ] each commit builds with warnings as errors
- [ ] all existing public headers and the supplied files are unchanged

---

## 10. Report to the owner

1. `git log --oneline main..HEAD` and `git status --short`
2. the checklist of Section 9 with yes or no
3. the complete output of `scripts/compare_2_3.sh`
4. the last lines of `check_all.sh` and the new number of tests
5. the output of `git diff --stat v0.1-plan -- include/ofdm`
6. the complete content of `include/ofdm/phy/ofdm_modulator.hpp` and `src/phy/ofdm_modulator.cpp`
7. the time needed, and anything that was unclear or different from this document

Then stop. The owner decides about the merge and about activity 2.4.
