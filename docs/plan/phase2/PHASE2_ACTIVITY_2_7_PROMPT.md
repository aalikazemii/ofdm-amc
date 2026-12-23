# Task: implement activity 2.7 (main loop, metrics, result files)

**Repository:** `~/fara/ofdm-amc` (WSL Ubuntu 24.04, C++20)
**Roadmap:** Phase 2, WBS 2.7, 5 hours, Days 11-12
**Result:** `ofdm_sim --config FILE` runs a real simulation for all SNR points and writes a CSV and a JSON file. Complete simulations are compared with an independent Python version.

This activity connects the finished blocks. In Phase 2 the program can simulate only the **AWGN channel with a fixed modulation**. Do not start channel estimation, a perfect-CSI block, a ZF or MMSE equaliser, noise estimation or adaptive modulation: they belong to Phase 3. Do not start the full AWGN validation (2.8). No threads.

---

## 1. Rules

1. **Do not change any existing public header** in `include/ofdm/`. If the task cannot be done without that, stop and report why.
2. **These files are finished. Do not change them:** everything in `python/ofdmlab/`, everything in `tests/golden/`, and `scripts/compare_2_1.sh` to `compare_2_7.sh`.
3. **Do not open the files in `python/ofdmlab/` before the comparison passes.** Write the C++ code from this document. If a value differs, look for the error in the C++ code first. If you believe that the reference is wrong, stop and report it with your reasoning.
4. Never write an expected value into the code only to make a test pass, never relax a tolerance, and never change a seed or a number of frames to make a test pass.
5. No new library. No memory allocation of your own inside the frame loop.
6. Work on the branch `feat/2.7-simulation`. Do not merge, tag or push. Do not move existing tags. Do not use `git add -A`.
7. **Every commit must build without warnings and pass its tests**, with warnings as errors.
8. When you report, everything must be committed and `git status --short` must be empty.

---

## 2. Before you start

```bash
cd ~/fara/ofdm-amc
git status --short --branch
git log --oneline --decorate -5
ls src/channel/tdl_channel.cpp                     # activity 2.6 must be on main
git diff --stat v0.1-plan -- include/ofdm          # the seven new headers of 2.1 to 2.6
ls python/ofdmlab/{simulation,golden_2_7}.py tests/golden/run_results.json tests/golden/run/*.json scripts/compare_2_7.sh
```

- The current branch must be `main`, and activity 2.6 must be merged. Otherwise stop and report it.
- Allowed new files: those of the last command (five configuration files in `tests/golden/run/`) and this file in `docs/plan/`. If anything else is modified or untracked, stop and report the names.
- Read `include/ofdm/sim/link_simulator.hpp`, `core/workspace.hpp`, `sim/metrics.hpp`, `core/config.hpp` and the interfaces in `rx/` and `link/` first.

Then:

```bash
git switch -c feat/2.7-simulation
```

First commit, supplied files unchanged: `test: add Python reference and golden data for activity 2.7`

---

## 3. The main loop: `LinkSimulator::runPoint` [MC-1]

The function is declared in the frozen header. Define it in `src/sim/link_simulator.cpp`. It must have its **final form**: it uses all stages through their interfaces, so that Phase 3 only exchanges blocks and does not change the loop.

**Before the loop**

- `sigma2 = conv::noiseVarianceFromSnrDb(snrDb)`
- one `FrameLayout`, one `Workspace`, one `BitSource`
- two vectors `yData` and `hData` with `dataRePerFrame()` values (the frozen `Workspace` has no buffer for them)
- one generator: `Rng rng(cfg.seed, pointIndex)`
- `policy->reset()`
- first modulation: `la.fixedModulation` if `la.policy` is `"fixed"`, otherwise QPSK

**In every frame `f` = 0, 1, 2, ..., in this order**

1. `channel->advanceFrame(rng)`
2. `BitSource::fillFrame(rng, tx)`, where `tx` is the first `dataRePerFrame * bitsPerSymbol` entries of `txBits()`
3. `map`, `buildGrid`, `modulate`, `channel->apply`
4. `rng.addCawgn(rxTime, sigma2)`
5. `demodulate`, `estimator->estimate`, `noiseEstimator->estimate`
6. copy the data subcarriers: `extractData` for `yData`, and for `hData` the values of `channelEstimate()` at `m * nActive + a` for all data positions `a`, in the same order
7. `equalize(yData, hData, noiseVariance, equalized, postSnr)`, `demapHard`
8. `BitSource::countErrors`, `metrics.add`, and `usage` of the current modulation plus 1
9. `decision = policy->select(postSnr)`; then the modulation of the next frame (see below); if it differs from the current one, `metrics.switches` plus 1
10. **stop** if `packetErrors >= minPacketErrors` **and** at least `minFrames` frames are done; stop in any case after `maxFrames` frames

The random numbers are drawn only in steps 1, 2 and 4, in this order.

**Modulation of the next frame [LA-5]**

- Fixed policy: always the same modulation. Do **not** create a `FeedbackChannel`.
- Otherwise: `FeedbackChannel(d - 1)` with `d = la.feedbackDelayFrames`, created before the loop; the next modulation is `pushAndPop(decision)`.
- `d = 0` without the fixed policy (the genie case) is not available: raise `std::logic_error` before the loop. Without this check, `d - 1 = -1` would become a huge size. With the fixed policy, `d = 0` is allowed.

---

## 4. Placeholders for Phase 3

The constructor of `LinkSimulator` rejects a missing stage, but five blocks do not exist yet. Write neutral placeholders in the **private** file `src/sim/phase2_placeholders.hpp` (not in `include/`):

| Interface | Behaviour |
|---|---|
| `IChannelEstimator` | writes 1 to every value, because `H = 1` in AWGN |
| `INoiseVarianceEstimator` | returns the `sigma^2` given to its constructor |
| `IEqualizer` | copies `Y` to `xHat` unchanged; every `postSnr` is `1 / noiseVar` |
| `ICqiEstimator` | raises `std::logic_error`; it is never called |
| `ILinkAdaptationPolicy` | returns the configured modulation |

They contain no division by `H` and no estimation. Each class has a comment that names the activity that replaces it (3.1/3.2, 3.3, 3.3, 3.5, 3.5).

---

## 5. New public files

### 5.1 `include/ofdm/sim/monte_carlo_runner.hpp`, with `src/sim/monte_carlo_runner.cpp`

```cpp
// Runs all SNR points of a configuration. Spec: C10, [MC-1].
class MonteCarloRunner {
public:
    /// Raises ConfigError if the configuration needs a block that does not exist yet,
    /// and std::invalid_argument if cfg is null.
    explicit MonteCarloRunner(ConfigPtr cfg);

    std::size_t pointCount() const noexcept;
    /// One SNR point with new blocks and its own random stream. index < pointCount(), else std::out_of_range.
    PointResult runPoint(std::size_t index) const;
    /// All points in order. onPoint is called after each point.
    std::vector<PointResult> run(const std::function<void(const PointResult&)>& onPoint = {}) const;
};
```

- The SNR values come from `snrPoints()`. The random stream of a point is its **index**.
- **All blocks are created again for every point.** The channel cannot be reset, and the noise variance belongs to one point.
- **Supported in Phase 2:** `channel.type` = `awgn`, `link_adaptation.policy` = `fixed`, `receiver.estimator` = `perfect`, `receiver.equalizer` = `zf`, `receiver.noise_variance` = `genie`. Check them in this order. For anything else raise `ConfigError`, for example: `channel.type 'tdl' is not available yet: it needs the receiver of Phase 3`. The message contains the key and the value. Never use another block silently.
- In AWGN the values `perfect`, `zf` and `genie` select the placeholders. The result is the same as with the real blocks, because `H = 1`. Write this in a comment.

### 5.2 `include/ofdm/sim/result_writer.hpp`, with `src/sim/result_writer.cpp`

```cpp
// Result files of a simulation. Spec: [MET-1..3], [MC-2].
struct Interval { double low, high; };

/// 95 % Wilson interval of errors / trials.
Interval wilsonInterval(std::int64_t errors, std::int64_t trials);

class ResultWriter {
public:
    /// Creates the folder cfg.outputDir and the CSV file with its header line.
    /// Raises std::runtime_error with the path if this is not possible.
    explicit ResultWriter(const SimConfig& cfg);

    /// Appends one line and flushes it.
    void addPoint(const PointResult& result);
    /// Writes <profile>_run.json.
    void writeRunInfo(double durationSeconds, const std::string& startTimeUtc);

    const std::filesystem::path& csvPath() const noexcept;
};
```

**Wilson interval**, with `p = errors / n` and `z = 1.96`:

```
( p + z^2/(2n)  -+  z * sqrt( p (1-p) / n + z^2 / (4 n^2) ) ) / ( 1 + z^2/n )
```

`low` is exactly 0 for 0 errors, and `high` is exactly 1 if all trials are errors. For `n = 0` the result is 0 and 1. Negative numbers or `errors > trials` raise `std::invalid_argument`.

**File `<profile>.csv`**: one header line, then one line per SNR point, separated by commas, line end `\n`:

```
snr_db,frames,bits,bit_errors,ber,packets,packet_errors,per,per_ci_low,per_ci_high,goodput_bps,spectral_efficiency,frames_qpsk,frames_16qam,frames_64qam,modulation_changes
```

- Counters are written as integers. Decimal numbers are written with `std::to_chars` without a precision, which gives the shortest text that reads back as exactly the same value and does not depend on the language settings.
- Goodput and spectral efficiency use the frame duration and the bandwidth of `derive()`.
- The file contains **no** time, date or version, because the same seed must give a byte-identical file.
- An existing file of the same name is overwritten.
- `profile` is used as a file name. If it is empty or contains anything other than letters, digits, `_`, `-` and `.`, or if it begins with `.`, raise `ConfigError` before anything is simulated.

**File `<profile>_run.json`** with these keys: `config` (complete, from `toJson`), `program_version`, `compiler`, `start_time` (UTC, for example `2026-12-23T09:15:00Z`), `duration_s`, `frames` (sum over all points), `frames_per_second`.

`program_version` comes from `git describe --always --dirty --tags` when CMake is configured, or is `unknown` without Git.

### 5.3 Command-line tool: `src/main.cpp`

| Call | Behaviour |
|---|---|
| `ofdm_sim --config F` | **new:** run the simulation and write both files |
| `ofdm_sim --config F --describe` | unchanged, exactly the same output |
| `ofdm_sim --config F --validate-only` | unchanged |

- Order for a run: load the file, check the supported blocks, open the output files, and only then simulate. A wrong folder is found before the simulation and not after it.
- Progress goes to `stderr`, one line per point, for example `[3/12] SNR 4 dB: 200 frames, BER 5.65e-02, PER 1.00e+00`.
- At the end, print the path of the CSV file to `stdout`.
- Exit codes: 0 success; 1 for a `ConfigError` (`configuration error: ...`) and for an output problem (`output error: ...`), both on `stderr`; 2 for a wrong command line.

The old note "(simulation engine: Phase 2, WBS 2.7)" disappears. If an existing test expects it, update this test. This is a planned change: add a line to the Change Log in `docs/assumptions.md`.

---

## 6. Unit tests

Write the tests first and see them fail. Then write the code. New test files: `tests/test_run_point.cpp`, `tests/test_monte_carlo_runner.cpp`, `tests/test_result_writer.cpp`.

**`RunPoint`** (create `LinkSimulator` directly, with the real blocks of activities 2.1 to 2.5 and the placeholders, or with small test blocks)

| Test | Expected |
|---|---|
| `NoNoise` | 300 dB, all modulations, 20 frames: 0 bit errors; goodput and spectral efficiency equal the peak values of `derive()`, relative error below `1e-12` |
| `StopsWhenBothMinimaAreReached` | QPSK at 0 dB (every packet is wrong): `min_packet_errors` 10, `min_frames` 7 gives 7 frames; `min_packet_errors` 50, `min_frames` 2 gives 13 frames (4 packets per frame) |
| `StopsAtMaxFrames` | 300 dB, `max_frames` 9: 9 frames |
| `SameSeedSameResult` | all counters equal in two runs |
| `EveryPointHasItsOwnStream` | the same SNR with point index 0 and 1 gives different bit errors |
| `FeedbackDelay` | `la.policy` = `"threshold"` and a test policy whose decisions are QPSK, 16-QAM, 64-QAM, QPSK, 16-QAM, ... in turn; 9 frames without noise. Frames per modulation and changes: `d` = 1: 4, 3, 2 and 8; `d` = 2: 5, 2, 2 and 7; `d` = 3: 5, 2, 2 and 6 |
| `FixedModulationAllowsDelayZero` | fixed policy with `d` = 0 runs normally |
| `GenieDelayThrows` | `d` = 0 without the fixed policy raises `std::logic_error` |
| `ReceiverBlocksGetTheRightData` | test blocks that check the sizes of all spans, that `yData` contains the received data symbols, and that `hData` contains the estimate at the data positions (use a different value for each position) |
| `Placeholders` | behaviour of Section 4 |

**`MonteCarloRunner`**

| Test | Expected |
|---|---|
| `GoldenData` | the four configurations of `tests/golden/run_results.json` (`tests/golden/run/<name>.json`): all counters exactly, all decimal values within a relative error of `1e-9` |
| `OrderDoesNotMatter` | points calculated in reverse order give the same results as `run()` |
| `CallsBackAfterEachPoint` | once per point, in order |
| `RejectsMissingBlocks` | each unsupported value of Section 5.1 raises `ConfigError`, and the message contains key and value; also `configs/default.json` |
| `IndexOutOfRangeThrows` | `std::out_of_range` |

**`ResultWriter`** (write into a temporary folder of the test)

| Test | Expected |
|---|---|
| `Wilson` | 30 of 1000: 0.021094 to 0.042504 within `1e-6`; 0 of 1000: exactly 0 to 0.003827 within `1e-6`; 1000 of 1000: high exactly 1; 0 of 0: 0 and 1; invalid numbers raise `std::invalid_argument` |
| `HeaderAndRows` | header exactly as in Section 5.2; 16 fields per line; `\n` as line end |
| `NumbersReadBackExactly` | every decimal number read from the file equals the original value bit by bit |
| `SameResultsSameBytes` | two files from the same results are byte-identical |
| `RunInfo` | all keys of Section 5.2 exist, and `configFromJson` accepts `config` |
| `CreatesTheFolder` | a folder with two missing levels is created |
| `UnwritableFolderThrows` | `/dev/null/x` raises `std::runtime_error` |
| `BadProfileNameThrows` | `a/b`, an empty name and `..` raise `ConfigError` |

**Command line** (with the existing CTest helper; the result files must be written below the build folder, not into the source tree)

| Test | Expected |
|---|---|
| `cli_run_small` | `tests/golden/run/run_demo_16qam_clean.json`: exit code 0, `stdout` contains `run_demo_16qam_clean.csv` |
| `cli_run_not_available` | `configs/default.json`: exit code 1, `stderr` contains `channel.type` |
| `cli_run_bad_output` | `tests/golden/run/run_bad_output.json`: exit code 1, `stderr` contains `output error` |

---

## 7. Checks

```bash
# 1. quick test while working
cmake --preset debug && cmake --build --preset debug
ctest --preset debug -R 'RunPoint|MonteCarloRunner|ResultWriter|cli_' --output-on-failure

# 2. comparison of complete simulations with Python
scripts/compare_2_7.sh                 # must end with: ACTIVITY 2.7: ALL CHECKS PASSED
scripts/compare_2_7.sh asan            # the same with the sanitizers
for i in 1 2 3 4; do scripts/compare_2_$i.sh | tail -n 1; done      # 673, 2337, 12408, 15873 lines
for i in 5 6; do scripts/compare_2_$i.sh | tail -n 1; done          # ALL CHECKS PASSED

# 3. everything, all five presets, warnings as errors
scripts/check_all.sh                   # must end with: ALL GREEN

# 4. nothing frozen or supplied was changed
git diff --stat v0.1-plan -- include/ofdm          # the nine new headers of Phase 2 only
git diff --stat main -- include src                # monte_carlo_runner, result_writer, placeholders, link_simulator.cpp, main.cpp
git status --short
```

`compare_2_7.sh` calls `ofdm_sim` itself. No `dump` program is needed.

**Check that the comparison can fail.** For a moment, use `pointIndex + 1` as the random stream, and run `scripts/compare_2_7.sh`. The counters must be `WRONG` and the exit code must be 1. Undo the change and run it again.

**Notes**

- If the counters of the first point agree and the others do not, the stream or the blocks are not created again for each point.
- If the number of frames differs by one, check the stop rule: the frame that reaches the minimum is counted.
- All existing tests must still pass. The total number of tests grows.
- If `scripts/validate_tests.py` requires new tests to be listed in a document, add them there.

---

## 8. Commits

1. `test: add Python reference and golden data for activity 2.7` (supplied files, unchanged)
2. `feat(sim): add main loop runPoint [MC-1, LA-5]` (with placeholders and the `RunPoint` tests)
3. `feat(sim): add Monte Carlo runner for all SNR points [C10]` (with its tests)
4. `feat(sim): add Wilson interval and result files [MC-2]` (with its tests)
5. `feat(cli): run simulations with ofdm_sim` (with the command-line tests, README and Change Log)

Update `README.md` (how to run a simulation; what is available in Phase 2) and `docs/README.md`. The folder `results/` must not be committed.

---

## 9. Finished when

- [ ] `runPoint` uses all stages and has the order of Section 3
- [ ] the two new headers have exactly the public interface of Section 5
- [ ] the placeholders are in `src/`, not in `include/`; no estimation and no division by `H` exists in `src/` or `include/`
- [ ] all tests of Section 6 exist and pass
- [ ] `compare_2_7.sh` ends with `ACTIVITY 2.7: ALL CHECKS PASSED` for `release` and `asan`
- [ ] `compare_2_1.sh` to `compare_2_6.sh` still agree
- [ ] the comparison was shown to fail with a wrong stream, and the change was undone
- [ ] the output of `--describe` is unchanged
- [ ] `check_all.sh` ends with `ALL GREEN`, with no warning
- [ ] each commit builds with warnings as errors
- [ ] all existing public headers and the supplied files are unchanged
- [ ] everything is committed

---

## 10. Report to the owner

1. `git log --oneline main..HEAD` and `git status --short`
2. the checklist of Section 9 with yes or no
3. the complete output of `scripts/compare_2_7.sh`
4. the content of `results/compare_2_7/run_demo_qpsk.csv` and `run_demo_qpsk_run.json`
5. the last lines of `check_all.sh` and the new number of tests
6. the output of `git diff --stat v0.1-plan -- include/ofdm`
7. the complete content of `src/sim/link_simulator.cpp`, `src/sim/phase2_placeholders.hpp`, `src/sim/monte_carlo_runner.cpp`, `src/sim/result_writer.cpp`, `src/main.cpp` and the two new headers
8. the time needed, and anything that was unclear or different from this document

Then stop. The owner decides about the merge and about activity 2.8.
