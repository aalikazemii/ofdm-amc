# Task: implement activity 2.2 (mapper and demapper for QPSK, 16-QAM and 64-QAM)

**Repository:** `~/fara/ofdm-amc` (WSL Ubuntu 24.04, C++20)
**Roadmap:** Phase 2, WBS 2.2, 7 hours, Days 6-7
**Result:** the class `QamModulator`, its unit tests (acceptance criterion AC-2), and a small program whose output is compared with an independent Python version.

Implement only activity 2.2. Do not start the resource grid, OFDM, the channel, estimation or an equaliser. Do not add soft decisions.

---

## 1. Rules

1. **Do not change any existing public header** in `include/ofdm/`: the 20 headers of Phase 1, `phy/crc16.hpp` and `phy/bit_source.hpp`. If the task cannot be done without that, stop and report why.
2. **These files are finished. Do not change them:** everything in `python/ofdmlab/`, `tests/golden/crc.json`, `tests/golden/qam.json`, `scripts/compare_2_1.sh`, `scripts/compare_2_2.sh`.
3. **Do not open the files in `python/ofdmlab/` before the comparison passes.** Write the C++ code from this document. If a value differs, look for the error in the C++ code first. If you believe that the reference is wrong, stop and report it with your reasoning.
4. Never write an expected value into the code only to make a test pass, and never relax a tolerance.
5. No new library. No memory allocation in `map` and `demapHard`.
6. Work on the branch `feat/2.2-qam`. Do not merge, tag or push. Do not move existing tags. Do not use `git add -A`.
7. **Every commit must build without warnings and pass its tests**, with warnings as errors. Run the build before each commit, not only at the end.

---

## 2. Before you start

```bash
cd ~/fara/ofdm-amc
git status --short --branch
git log --oneline --decorate -5
ls src/phy/bit_source.cpp                          # activity 2.1 must be on main
git diff --stat v0.1-plan -- include/ofdm          # only crc16.hpp and bit_source.hpp
ls python/ofdmlab/{qam,golden_2_2,compare}.py tests/golden/qam.json scripts/compare_2_2.sh
```

- The current branch must be `main`, and activity 2.1 must be merged. Otherwise stop and report it.
- Allowed new files: the five of the last command and this file in `docs/plan/`. If anything else is modified or untracked, stop and report the names.

Then:

```bash
git switch -c feat/2.2-qam
```

First commit, supplied files unchanged: `test: add Python reference and golden data for activity 2.2`

---

## 3. What to calculate

### 3.1 Mapper [MAP-1]

Each group of `k` bits gives one complex symbol, with `k` = 2, 4 or 6. The **first** half of the bits selects the real level `a_I`, and the **second** half selects the imaginary level `a_Q`. The first bit of each half is the most significant one.

```
s = (a_I + j * a_Q) / sqrt(E0),     E0 = 2 (M - 1) / 3 = 2, 10, 42
```

Bits of one axis and their level:

| Modulation | Bits -> level |
|---|---|
| QPSK | `0` -> -1, `1` -> +1 |
| 16-QAM | `00` -> -3, `01` -> -1, `11` -> +1, `10` -> +3 |
| 64-QAM | `000` -> -7, `001` -> -5, `011` -> -3, `010` -> -1, `110` -> +1, `111` -> +3, `101` -> +5, `100` -> +7 |

This is a Gray code. With `L = sqrt(M)` levels per axis and `g` the number formed by the bits of one axis, the level is `2 i - (L - 1)`, where `i` is the Gray decoding of `g`.

Examples:

| Modulation | Bits | Symbol |
|---|---|---|
| QPSK | `01` | `(-1 + j) / sqrt(2)` |
| 16-QAM | `1011` | `(3 + j) / sqrt(10)` |
| 64-QAM | `101100` | `(5 + 7j) / sqrt(42)` |

### 3.2 Bit decision [MAP-2]

For each axis with the received value `x` (real or imaginary part):

```
v = (sqrt(E0) * x + L - 1) / 2
i = v, limited to 0 ... L-1, then rounded half away from zero
g = i XOR (i >> 1)
```

The bits of `g`, most significant first, are the decided bits.

- **Limit before rounding.** `v` is limited as a `double`, before it is converted to an integer. Otherwise a very large value overflows.
- The value 0 lies exactly between two levels. The rule above gives the positive one.
- A value that is not a number (NaN) gives index 0, without undefined behaviour.

Use `conv::qamEnergy` and `conv::roundHalfAway` of `core/conventions.hpp`. Do not write the values of `E0` again.

---

## 4. Files and interface

**`include/ofdm/phy/qam_modulator.hpp`**, with `src/phy/qam_modulator.cpp`

```cpp
// Gray-mapped square QAM. Spec: C4, C6, [MAP-1], [MAP-2].
class QamModulator final : public IModulator {
public:
    /// Raises std::invalid_argument if the value is not QPSK, 16-QAM or 64-QAM.
    explicit QamModulator(Modulation modulation);

    Modulation modulation() const noexcept override;
    /// bits.size() must be syms.size() * bitsPerSymbol(), else std::invalid_argument.
    void map(std::span<const std::uint8_t> bits, std::span<cf64> syms) const override;
    /// The same rule for the sizes. No memory allocation.
    void demapHard(std::span<const cf64> syms, std::span<std::uint8_t> bits) const override;
};
```

One class covers all three modulations. Private members, such as a small level table filled in the constructor, are your choice.

**`tests/test_qam.cpp`**: the unit tests of Section 5.
**`tests/tools/dump_2_2.cpp`**: the comparison program of Section 6.

**CMake.** Add the source file to `ofdm_core` and the test file to `unit_tests`. Add the target `dump_2_2` in the same way as `dump_2_1`. Its output file must be `build/<preset>/dump_2_2`.

---

## 5. Unit tests (AC-2)

Write the tests first and see them fail. Then write the code. The test suite is named `QamModulator`. If a test is parameterised over the modulations, the word `QamModulator` must stay part of the test name.

| Test | Expected, for all three modulations |
|---|---|
| `Properties` | `modulation()` and `bitsPerSymbol()` are correct |
| `UnitAverageEnergy` | average of `|s|^2` over all `M` points is 1 within `1e-12` |
| `LevelTable` | every entry of the table in Section 3.1, for the real and for the imaginary axis, within `1e-15` |
| `Examples` | the three examples of Section 3.1 |
| `GrayNeighbours` | two points at the smallest distance differ in exactly one bit |
| `AllPointsRoundTrip` | all `M` points return their own bits |
| `MillionBitsWithoutNoise` | at least 1,000,000 random bits return without an error |
| `DecisionIsNearestPoint` | 100,000 random points with strong noise: the decision equals a search over all `M` points for the smallest distance |
| `FarOutside` | `1e6`, `1e300` and infinity, with both signs, give the outer level on each axis |
| `ZeroGivesPositiveLevel` | the symbol `0` gives the level +1 on both axes |
| `NotANumber` | NaN gives the lowest level; no sanitizer finding |
| `WrongSizesThrow` | one bit too many or too few raises `std::invalid_argument`, in `map` and in `demapHard` |
| `EmptyInput` | 0 bits and 0 symbols are accepted |
| `InvalidModulationThrows` | for example the value 8 |
| `GoldenData` | all entries of `tests/golden/qam.json`: `constellations`, `frames` and `decisions`; symbols within a relative error of `1e-9`, bits exactly |

Find the golden file with the compile definition `OFDM_SOURCE_DIR`.

---

## 6. Comparison program `dump_2_2`

Usage: `dump_2_2 tests/golden/qam.json`. It reads the **inputs** from the JSON file, runs the C++ classes, and prints the results to `stdout`.

**Inputs in the file**

| List | Fields to read | Fields that must **not** be read (expected values) |
|---|---|---|
| `constellations` | `modulation`; `bits` of each entry in `points` | `average_energy`, `re`, `im` |
| `frames` | `name`, `modulation`, `seed`, `stream` (unsigned 64-bit), `payload_bits`, `frame_bits` | `symbols` |
| `decisions` | `name`, `modulation`, `symbols` (pairs of real and imaginary part) | `bits` |

For `frames`, create the bits with `Rng` and `BitSource::fillFrame` of activity 2.1, and map them. This also tests that the two activities fit together.

**Output.** One value per line, fields separated by one space, line end `\n`, no other text, groups in this order:

```
point <modulation> <bits> <real> <imag>
energy <modulation> <average of |s|^2 over all points>
symbol <frame name> <index from 0> <real> <imag>
decision <name> <index from 0> <decided bits>
```

- All `point` lines of all modulations come first, then the three `energy` lines.
- `<modulation>` is 4, 16 or 64.
- Print decimal numbers with 17 significant digits, for example with `%.17g`. The comparison allows a relative error of `1e-9`, so the last digits may differ.

Example:

```
point 4 00 -0.70710678118654746 -0.70710678118654746
decision noisy_16qam 0 0110
```

(The bits in the second line only show the format.)

Exit code 0 on success. On a wrong call or an unreadable file, print a message to `stderr` and return 2.

---

## 7. Checks

```bash
# 1. quick test while working
cmake --preset debug && cmake --build --preset debug
ctest --preset debug -R QamModulator --output-on-failure

# 2. comparison of C++ and Python
scripts/compare_2_2.sh                 # must end with: ALL BLOCKS AGREE (2337 lines compared)
scripts/compare_2_2.sh asan            # the same with the sanitizers
scripts/compare_2_1.sh                 # activity 2.1 must still agree: 673 lines

# 3. everything, all five presets, warnings as errors
scripts/check_all.sh                   # must end with: ALL GREEN

# 4. nothing frozen or supplied was changed
git diff --stat v0.1-plan -- include/ofdm          # crc16.hpp, bit_source.hpp and qam_modulator.hpp
git diff --stat main -- python scripts/compare_2_1.sh tests/golden/crc.json
git status --short
```

**Check that the comparison can fail.** For a moment, exchange the real and the imaginary part in `map`, and run `scripts/compare_2_2.sh`. It must report `DIFFERENT` and exit code 1. Undo the change and run it again.

**Notes**

- All 98 existing tests must still pass. The total number of tests grows.
- `verify_phase1.py` reports headers beyond the first 20 as extra. This is expected; do not use it as a check in Phase 2.
- If `scripts/validate_tests.py` requires new tests to be listed in a document, add them there.

---

## 8. Commits

1. `test: add Python reference and golden data for activity 2.2` (supplied files, unchanged)
2. `feat(phy): add Gray-mapped QAM modulator [MAP-1, MAP-2]` (with its tests)
3. `test: add dump_2_2 for the comparison with Python`

Update `docs/README.md` if it lists documents or source files. The folder `results/` must not be committed.

---

## 9. Finished when

- [ ] the header has exactly the public interface of Section 4 and names its equation tags
- [ ] all tests of Section 5 exist and pass (AC-2)
- [ ] `compare_2_2.sh` ends with `ALL BLOCKS AGREE (2337 lines compared)` for `release` and `asan`
- [ ] `compare_2_1.sh` still ends with `ALL BLOCKS AGREE (673 lines compared)`
- [ ] the comparison was shown to fail with exchanged parts, and the change was undone
- [ ] `check_all.sh` ends with `ALL GREEN`, with no warning
- [ ] each commit builds with warnings as errors
- [ ] all existing public headers and the supplied files are unchanged

---

## 10. Report to the owner

1. `git log --oneline main..HEAD` and `git status --short`
2. the checklist of Section 9 with yes or no
3. the complete output of `scripts/compare_2_2.sh`
4. the last lines of `check_all.sh` and the new number of tests
5. the output of `git diff --stat v0.1-plan -- include/ofdm`
6. the complete content of `include/ofdm/phy/qam_modulator.hpp` and `src/phy/qam_modulator.cpp`
7. the time needed, and anything that was unclear or different from this document

Then stop. The owner decides about the merge and about activity 2.3.
