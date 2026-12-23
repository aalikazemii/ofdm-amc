# 10 — Exercises with Full Solutions

Work through the problems before reading the solutions. Every numeric answer was checked against a program/test run in this workspace (outputs quoted), and every "what fails" prediction is derived from the actual test bodies — mutations were **not** applied to the repository, which is read-only for this guide. If you do apply them in your own copy, rebuild with `cmake --build --preset release` and run the named tests; restore the file afterwards.

Difficulty: **L1** recall/reading, **L2** apply/experiment, **L3** analyse/break/debug.

---

## Part A — Reading and predicting

### Exercise 1 (L1) — FFT of a delta
Using the unitary DFT definition in `02` section 2, predict all eight values `X[0..7]` produced by `makeFftEngine(8)` on `x = {1, 0, 0, 0, 0, 0, 0, 0}`. Then give the value for $N=256$.

### Exercise 2 (L1) — Grid counts and bins
For the default profile (`N=256, K=200, N_CP=18, N_sym=14, D_f=8`), state: number of pilots, data positions and null bins per symbol; the first five and last five logical indices; the corresponding first five and last five FFT bins; and the first five pilot positions.

### Exercise 3 (L1) — DC bin
Which line of `src/phy/frame_layout.cpp` excludes DC, and what test checks that bin 0 is a null bin?

### Exercise 4 (L1) — ETU with the default CP
Why does `configs/default.json` with `channel.pdp = "ETU"` fail validation? Quote the rule and the exact error message. What single setting makes the same configuration load successfully?

### Exercise 5 (L1) — SNR sweep points
How many points does `snrPoints` return for the default `snr_db = [0, 36, 1]` and for the demo `[0, 30, 3]`? What is the last point in each case? Which of these does the shipped test check?

### Exercise 6 (L1) — Feedback delay
A `FeedbackChannel` is constructed with delay 2. If the policy pushes `QAM64, QAM16, QPSK, QPSK` one per frame, what are the four outputs? Why are the first two what they are?

### Exercise 7 (L1) — RNG statement order
In `include/ofdm/core/rng.hpp`, `addCawgn` computes `re` and `im` in two separate statements instead of writing `cf64{norm_(eng_), norm_(eng_)}` in one expression. Explain why, in terms of C++ evaluation order.

### Exercise 8 (L2) — Half the sampling rate
Repeat the EPA calculation of `02` section 9 at $F_s = 1.92$ MHz instead of 3.84 MHz. Which delays survive and with what normalised powers? Which delay rounds to 1 and why?

---

## Part B — Applying and experimenting

### Exercise 9 (L2) — Denser pilots
Change the default profile's `pilot_spacing` from 8 to 4. Does it still pass validation (check V11 explicitly)? Give the new numbers of pilots, data positions, efficiency, and for each modulation the bits/frame, packets/frame, padding, peak goodput and peak SE.

### Exercise 10 (L2) — Test filtering
Give the exact command to run only parameterised rule-rejection tests, the command to run only `Pn9` tests, and the command to run only tests whose names start with `Fft.`. How many tests does each select? Then explain why `-R 'RoundTrip'` selects 6 tests, not 1.

### Exercise 11 (L2) — Warning divergence
Compile `int main() { int i = -1; unsigned u = i; return 0; }` with GCC 13 using `-Wconversion`, and with Clang 18 using `-Wconversion`. Which compiler warns, and under which flag name is the warning reported? What must be added for GCC to report it too?

### Exercise 12 (L2) — Relative paths in CLI tests
`CMakeLists.txt:84-85` passes `-DWORKDIR=${CMAKE_CURRENT_SOURCE_DIR}` to `RunAndCheck.cmake` for every CLI test. Explain what would go wrong with `cli_describe_default` if `WORKDIR` were not set, tracing the path from `add_test` to the `--config configs/default.json` argument. (This is errata E7 in `docs/archive/phase1/PHASE1_DOCUMENTATION.md`.)

### Exercise 13 (L3) — Add validation rule V15
Add a rule **V15**: `n_symbols_per_frame` must not exceed 200. (a) Where in `validate()` would you insert it and why there? (b) Write the check, message and `throw`. (c) Add one parameterised test case so `Rules/ConfigReject` covers it. (d) What new test counts should appear? (e) Which existing tests, if any, would the new rule affect?

### Exercise 14 (L2) — Boundary CP via the CLI
Write a minimal JSON file in `/tmp` (not in the repo) setting `channel.pdp = "ETU"` and `ofdm.n_cp = 19`. Run `ofdm_sim --validate-only` and `--describe` on it. What are the exit code, the derived `T_CP`, `T_sym`, `T_frame`, `eta`, `L-1` and `rho`? (Printed to the precision of `--describe`.)

---

## Part C — Breaking things and diagnosing

### Exercise 15 (L3) — Truncate instead of round
Suppose `src/channel/pdp.cpp:52` is changed from `std::lround` to a plain truncating conversion `static_cast<int>(tauS * fsHz)`. Which PDP test fails first, with what delays, and what happens to the power of the 190 ns tap in EPA? Why is this a C9 violation?

### Exercise 16 (L3) — Non-unitary FFT
Suppose `src/dsp/pocketfft_engine.cpp:16` sets `scale_ = 1.0` instead of `1.0 / std::sqrt(n)`. List which of the 14 FFT-related CTest tests fail and which still pass, with a one-line reason each. (Hint: the convolution theorem still holds for the same reason on both sides — check it.)

### Exercise 17 (L3) — Seed collision
Suppose the `Rng` constructor at `include/ofdm/core/rng.hpp:27-31` is replaced by `eng_.seed(baseSeed + streamId);`. Which of the four `Rng.*` tests fail, and why do the others still pass?

### Exercise 18 (L3) — An untested boundary
Suppose the V10 condition at `src/core/config.cpp:286` is changed from `o.nCp < dMax` to `o.nCp <= dMax`. Which of the 77 CTest tests fail? If none, does that mean the change is correct? Propose the missing test and the configuration that exposes it (use the result of Exercise 14).

---

# Solutions

## Solution 1
For $x=\delta[n]$, every sum has only the $n=0$ term: $X[k]=\frac1{\sqrt N}\cdot 1\cdot e^0=\frac1{\sqrt N}$. For $N=8$, $1/\sqrt8=0.353553390\ldots$; the real compiler output (`docs/learn/examples/ex04_fft8.cpp`) is:

```text
X[0] = (0.353553,0.000000)
X[1] = (0.353553,0.000000)
X[2] = (0.353553,0.000000)
X[3] = (0.353553,0.000000)
X[4] = (0.353553,0.000000)
X[5] = (0.353553,0.000000)
X[6] = (0.353553,0.000000)
X[7] = (0.353553,0.000000)
1/sqrt(8) = 0.353553
round-trip max error = 0.000000
```

For $N=256$, $1/\sqrt{256}=0.0625$; the same fact is checked by `Fft.DeltaTransformsToConstant` for $N=64$ (`tests/test_fft.cpp:160-172`).

## Solution 2
From `02` section 5 and `ex05_bins.cpp` (real output):

```text
N=256 K=200 CP=18
pilots=25 data=175 null=56
first 5 logical l : -100 -99 -98 -97 -96
last  5 logical l : 96 97 98 99 100
first 5 FFT bins  : 156 157 158 159 160
last  5 FFT bins  : 96 97 98 99 100
first 5 pilots    : 0 8 16 24 32
```

Numbers: $n_{\text{pilot}}=\lceil200/8\rceil=25$, $n_{\text{data}}=200-25=175$, null bins $=256-200=56$ (DC bin 0 plus guard bins 101–155). Logical indices run $-100\ldots-1,1\ldots100$; bins use $(\ell\bmod 256+256)\bmod 256$, so $-100\to156$, $-1\to255$, $1\to1$, $100\to100$. Tests: `FrameLayout.DefaultCounts` and `DefaultGoldenValues`.

## Solution 3
Line 18 of `src/phy/frame_layout.cpp`:

```cpp
        if (l == 0) continue;   // DC is never active [GRID-1]
```

The loop runs `l` from `-half` to `half` (`:17`), so skipping 0 gives 200 active indices from a range of 201 values. Bin 0 ends up as a null bin because the null-bin loop (`:31-35`) marks only active bins and collects every unmarked bin; `FrameLayout.DefaultGoldenValues` checks `nullBins[0] == 0`.

## Solution 4
At 3.84 MHz the ETU table samples to `d_max = 19` while the default `N_CP = 18`. `validate` applies V10 (`src/core/config.cpp:286-289`) and `configFromJson` turns it into:

```text
[V10] cyclic prefix too short: N_CP = 18 < L - 1 = 19
```

With `"allow_isi": true` the guard `!c.channel.allowIsi` is false, so validation passes; `Config.AllowIsi` checks this and `ex11_config_error.cpp` prints `accepted with allow_isi: bad` for a config named `bad` (real output; the same message appears with ETU via the CLI: `cli_reject_bad_cp` fails without the flag).

## Solution 5
The formula in `src/core/config.cpp:352`:

```cpp
    const int count = static_cast<int>(std::floor((stop - start) / step + 1e-9)) + 1;
```

- Default `[0, 36, 1]`: $(36-0)/1+10^{-9}\to\lfloor36.000000001\rfloor+1=37$ points, last $0+36\cdot1=36$. (Verified with a Python transcription of the same formula: `count = 37 last = 36.0`.)
- Demo `[0, 30, 3]`: $(30-0)/3+10^{-9}\to\lfloor10.000000001\rfloor+1=11$ points, last $30$.

`Config.SnrPoints` (`tests/test_config.cpp:125-132`) checks only the demo profile: `pts.size() == 11`, `front()==0.0`, `back()==30.0`, `pts[1]==3.0`.

## Solution 6
Outputs: `QPSK, QPSK, QAM64, QAM16`.

`FeedbackChannel(2)` initialises `q_` with two `Modulation::QPSK` entries and `d_ = 2` (`include/ofdm/link/feedback_channel.hpp:12-13`). Each `pushAndPop(decision)` pushes the new decision to the back, reads and removes the front (`:15-21`). Call 1 pushes `QAM64`, queue becomes `[QPSK, QPSK, QAM64]`, output `QPSK`. Call 2 pushes `QAM16`, output `QPSK`. Call 3 pushes `QPSK`, output `QAM64`. Call 4 pushes `QPSK`, output `QAM16`. Checked by `Interfaces.FeedbackChannelDelayTwo` (`tests/test_interfaces.cpp:189-195`).

## Solution 7
In `cf64{norm_(eng_), norm_(eng_)}` the two function-call arguments are indeterminately sequenced (since C++17) and their evaluation order is **unspecified** — a compiler may evaluate the second `norm_(eng_)` first. The two calls mutate the same engine and distribution state, so which draw lands in the real part vs the imaginary part depends on the compiler. Separate statements `const double re = norm_(eng_); const double im = norm_(eng_);` (`rng.hpp:40-41`) fix the order, making the generated sequence reproducible across compilers. (The distribution value to a given variable is unchanged in distribution, but the stream mapping changes.) `Rng.Determinism` checks repeatability on one build; the two-statement form is what makes it portable.

## Solution 8
Compute $\tau F_s$ with $F_s = 1.92\times10^6$ and round half away from zero:

| $\tau$ (ns) | $\tau F_s$ | $d$ |
|---|---|---|
| 0 | 0 | 0 |
| 30 | 0.0576 | 0 |
| 70 | 0.1344 | 0 |
| 90 | 0.1728 | 0 |
| 110 | 0.2112 | 0 |
| 190 | 0.3648 | 0 |
| 410 | 0.7872 | 1 |

All taps except 410 ns round to delay 0; 410 ns rounds to 1 because 0.7872 > 0.5. The merged powers are $P_0 = 1 - P_1$ and $P_1 = p_{410}/\text{total}$. Real program output (`samplePdp3gpp("EPA", 1920000.0)`):

```text
EPA@1.92MHz: d=0 P=0.99732752439050965 d=1 P=0.0026724756094903507
```

So the profile at half the sample rate has only delays $\{0,1\}$, and the old "delay 2" tap is gone.

## Solution 9
Pilots at positions $0,4,8,\ldots,196$: $\lceil200/4\rceil=50$; data $=200-50=150$; $n_{\text{null}}=56$ unchanged. V11: $d_{\max}=2$ (EPA), $D_f(d_{\max}+1)=4\cdot3=12\le256$, so the configuration is valid. Efficiency: $(150/200)\cdot(256/274)=0.75\cdot0.9343066=0.7007299270\ldots$ Real program output (a temporary probe built against `libofdm_core.a`, similar to `ex08_derived.cpp`):

```text
Df=4 pilots=50 data=150 eta=0.7007299270072993 | QPSK bits=4200 pkts=4 pad=40 g=4.100271115745568 se=1.3667570385818559 | 16-QAM bits=8400 pkts=8 pad=80 g=8.200542231491136 se=2.7335140771637119 | 64-QAM bits=12600 pkts=12 pad=120 g=12.300813347236705 se=4.100271115745568
```

Summary (`g` is Mb/s, `se` in bit/s/Hz):

| Mod | bits/frame | pkts | pad | peak goodput | peak SE |
|---|---|---|---|---|---|
| QPSK | 4200 | 4 | 40 | 4.1003 Mb/s | 1.3668 |
| 16-QAM | 8400 | 8 | 80 | 8.2005 Mb/s | 2.7335 |
| 64-QAM | 12600 | 12 | 120 | 12.3008 Mb/s | 4.1003 |

Notice that more pilots lower η from 0.8175 to 0.7007, but QPSK goodput is unchanged (still 4 packets) because the packet count is set by integer division.

## Solution 10
- `ctest --preset release -R 'Rules/ConfigReject'` → **15** tests (`100% tests passed, 0 tests failed out of 15`).
- `ctest --preset release -R 'Pn9'` → **2** tests (`100% tests passed, 0 tests failed out of 2`).
- `ctest --preset release -R '^Fft\\.'` → **6** tests (`100% tests passed, 0 tests failed out of 6`).

`-R` is an unanchored regular-expression search. `RoundTrip` appears in six CTest names: `Sizes/FftSizes.RoundTrip/64`, `/100`, `/256`, `/1024`, plus `Config.RoundTrip` and `Interfaces.ModulationIndexRoundTrip`; hence 6 tests pass (`100% tests passed, 0 tests failed out of 6`). Anchoring with `^Config\\.RoundTrip$` would select exactly one.

## Solution 11
Real outputs from this workspace:

```text
$ g++ -std=c++20 -Wconversion -fsyntax-only /tmp/probes/warn_signconversion.cpp
(no diagnostics; rc=0)

$ clang++ -std=c++20 -Wconversion -fsyntax-only /tmp/probes/warn_signconversion.cpp
/tmp/probes/warn_signconversion.cpp:3:18: warning: implicit conversion changes signedness: 'int' to 'unsigned int' [-Wsign-conversion]
    3 |     unsigned u = i;
      |              ~   ^
1 warning generated.
```

GCC's `-Wconversion` alone did not flag `int` → `unsigned`; Clang did, under the `-Wsign-conversion` name. Adding `-Wsign-conversion` for GCC reports:

```text
$ g++ -std=c++20 -Wsign-conversion -fsyntax-only /tmp/probes/warn_signconversion.cpp
/tmp/probes/warn_signconversion.cpp:3:18: warning: conversion to ‘unsigned int’ from ‘int’ may change the sign of the result [-Wsign-conversion]
```

That is why `CMakeLists.txt:26-27` enables both flags.

## Solution 12
`add_test` runs `cmake -DEXE=... -DEXPECT_EXIT=0 -DARGS=--config|configs/default.json|--describe -DWORKDIR=... -DSTDOUT_FILE=tests/data/describe_default.txt -P cmake/RunAndCheck.cmake`. Inside `RunAndCheck.cmake`, `execute_process` runs the executable in `WORKING_DIRECTORY "${WORKDIR}"`. With `WORKDIR` set to the source root, the relative argument `configs/default.json` resolves to `<repo>/configs/default.json` and the relative golden file to `<repo>/tests/data/describe_default.txt`. Without `-DWORKDIR`, lines 15–17 default it to `${CMAKE_CURRENT_LIST_DIR}` = `<repo>/cmake`; then `configs/default.json` does not exist there. CLI11's `ExistingFile` check fails before `main`, so `ofdm_sim` prints `usage error: --config: File does not exist: configs/default.json` and exits 2, while the test expects exit 0 and matching golden stdout — `cli_describe_default` would fail. (The `CONFIG` fixtures `tests/data/...` would fail the same way.) That is errata E7 as summarised in `05`.

## Solution 13
(a) Insert it immediately after the V4 block in `src/core/config.cpp:235-238` (or at the very end after V14 at `:341`). Right after V4 is logical because both rules constrain `n_symbols_per_frame`; the order of `if` statements does not affect existing tests because the new rule only triggers for `nSymbolsPerFrame > 200`, which no other rule rejects first for values like 500.

(b) Code:

```cpp
    // V15
    if (o.nSymbolsPerFrame > 200) {
        throw ConfigError("[V15] n_symbols_per_frame must be <= 200: N_sym = " +
                          std::to_string(o.nSymbolsPerFrame));
    }
```

(c) Append one entry to the `::testing::Values(...)` list in `tests/test_config.cpp:160-174`:

```cpp
        RejectCase{"V15_too_many_symbols", {{"/ofdm/n_symbols_per_frame", 500}}, "V15"},
```

(Keep the trailing `,` rules valid; the lambda at `:175` uses `tc.param.name` for the CTest name `Rules/ConfigReject.ThrowsWithRuleId/V15_too_many_symbols`.)

(d) Rebuild (`cmake --build --preset release`). The GoogleTest run grows from 66 to **67** tests, and CTest from 77 to **78** registered tests. `ctest --preset release -R V15_too_many_symbols` should run 1 test and pass; the full suite remains green. (Also update the comment `V1..V14` in `include/ofdm/core/config.hpp:81` and documents such as `docs/assumptions.md` if this were a real change.)

(e) No existing test is affected: the only shipped configs use `n_symbols_per_frame = 14`, and the parameterised cases touch other fields. The new test itself passes because `n_symbols = 500` survives V1–V14 and then throws `[V15]`. Sanity check that 500 is not rejected earlier: V1 `N=256≥16`; V2 `K=200` even in `[2,254]`; V3 CP=18 in `[0,256]`; V4 `500≥1`; V5–V7 unchanged valid; V8 `availableBits = 2·500·175 = 175000 ≥ 1040` passes; V9–V14 unchanged valid. With the rule inserted after V4 it fires before those, which is fine.

## Solution 14
The file `/tmp/etu19.json` (outside the repo):

```json
{"channel": {"pdp": "ETU"}, "ofdm": {"n_cp": 19}}
```

Omitted keys and sections take their `SimConfig` defaults (`profile` defaults to `"default"`). Real run:

```text
$ ./build/release/ofdm_sim --config /tmp/etu19.json --validate-only
OK: default
rc=0

$ ./build/release/ofdm_sim --config /tmp/etu19.json --describe | sed -n '1,8p'
profile            default
N / K / N_CP / D_f 256 / 200 / 19 / 8
F_s                3.840 MHz   T_s 260.42 ns
T_u / T_CP / T_sym 66.67 / 4.95 / 71.61 us
T_frame            1.0026 ms (14 symbols)
pilots / data / null per symbol  25 / 175 / 56   data RE per frame 2450
efficiency eta     0.8145
channel            tdl ETU, L-1 = 19 samples, rho = 0.9520
```

So exit code 0; $T_{CP}=19\cdot260.42\text{ ns}=4.95$ µs, $T_{sym}=71.61$ µs, $T_{frame}=14\cdot71.61=1.0026$ ms, $\eta=0.814545\ldots$, $d_{\max}=19$, $\rho=0.951974\ldots$. Validation passes because V10 needs $N_{CP}\ge d_{\max}$ ($19\ge19$) and V11 needs $8\cdot(19+1)=160\le256$.

## Solution 15
With truncation, EPA's 410 ns tap at 3.84 MHz gives $1.5744\to1$ instead of $2$, and the 190 ns tap gives $0.7296\to0$ instead of $1$. All other taps also truncate to 0, so delays become `{0, 1}` instead of `{0, 1, 2}`. `Pdp.EpaGolden` (`tests/test_pdp.cpp:29-32`) checks delays first with exact equality (`ASSERT_EQ`), so it fails immediately on `pdp.delays == {0,1,2}`; the 190 ns tap's power (~0.006122 after normalisation in the correct version) has been merged into delay 0, so the powers and sum checks would also break. `Pdp.EvaGolden` and `Pdp.EtuGolden` fail for the same reason (fractional-sample taps collapse into smaller delays; e.g. ETU's 200 ns tap $0.768\to0$ under truncation). This violates convention C9 (round half away from zero) which fixes the sampling grid reproducibly.

## Solution 16
With `scale_ = 1.0`, forward produces $\sqrt N$ times the unitary value and inverse produces $\sqrt N$ times the unitary inverse. Test-by-test:

| Test(s) | Result | Reason |
|---|---|---|
| `Sizes/FftSizes.RoundTrip/{64,100,256,1024}` (4) | **fail** | forward then inverse now scales the signal by $N$ (error far above `1e-12`) |
| `Sizes/FftSizes.Parseval/{64,100,256,1024}` (4) | **fail** | energy $\sum|X|^2$ is $N$ times larger than $\sum|x|^2$ |
| `Fft.DeltaTransformsToConstant` | **fail** | `X[k] = 1` instead of `1/sqrt(64) = 0.125` |
| `Fft.ForwardMatchesDefinition` | **fail** | compared against the reference sum with $1/\sqrt N$ |
| `Fft.InverseMatchesDefinition` | **fail** | compared against the Hermitian reference with $1/\sqrt N$ |
| `Fft.CircularConvolutionTheorem` | **passes** | both $X$ and $Y$ are computed with the same unscaled forward transform, so $Y' = \sqrt N Y = \sqrt N H X = H X'$ still holds: the theorem only depends on the forward scaling, not on it being unitary |
| `Fft.InPlaceIsBitIdentical` | **passes** | compares the buggy in-place result against the identically buggy out-of-place result |
| `Fft.BadArguments` | **passes** | tests exceptions, not values |

Total: 11 of the 14 FFT tests would fail. The passing convolution test shows why `Parseval`, `RoundTrip`, and `DeltaTransformsToConstant` are needed to pin the unitary convention C2.

## Solution 17
With `eng_.seed(baseSeed + streamId)`:

- `Rng.NoSeedPointCollision` **fails**: `drawBits(1, 1, 256)` and `drawBits(2, 0, 256)` both seed with `2`, so the outputs are identical, violating the test's inequality.
- `Rng.ComplexNoiseStatistics` **passes**: the noise distribution/variance is unchanged (this is one stream, not a collision check).
- `Rng.Determinism` **passes**: the same input still gives the same output.
- `Rng.StreamIndependence` **passes**: `(42, 3)` seeds 45 and `(42, 4)` seeds 46, which differ.

That is exactly why `NoSeedPointCollision` exists: `seed + streamId` produces collisions between `(seed, point)` pairs (e.g. `(1,1)` and `(2,0)`), so Phase 2 sweeps would silently reuse streams. The real implementation mixes both 64-bit values through `std::seed_seq` (four 32-bit words).

## Solution 18
Changing `o.nCp < dMax` to `o.nCp <= dMax` affects only the case `nCp == dMax` (and `allowIsi == false`): previously valid, now rejected. Check every test that reaches V10:

- The default and demo configs have `nCp = 18`/`16` and `dMax = 2`/`4`: `18 <= 2` and `16 <= 4` are false, so they still pass.
- `Rules/ConfigReject.../V10_etu_cp` uses ETU with `nCp = 18`, `dMax = 19`: `18 <= 19` is true, so it still throws `[V10]` as expected.
- `Config.AllowIsi` sets `allow_isi = true`, so the V10 branch is skipped entirely.
- `cli_reject_bad_cp` uses the same ETU case and still fails with `[V10]` at exit 1.

So **none of the 77 tests fail**. The mutation is still a real bug: it rejects the valid boundary configuration `nCp == dMax` (no ISI is present when the CP equals the maximum delay, because the CP covers exactly $d_{\max}$ samples). The missing test is a positive boundary case: `ETU` with `n_cp = 19`, which Exercise 14 shows is accepted (`OK: default`, exit 0, `L-1 = 19 samples`). Adding e.g. `TEST(Config, EtuCpBoundaryAccepted)` with `EXPECT_NO_THROW(configFromJson(j))` (plus the CLI fixture if desired) would make the suite go red under this mutation. This exercise shows that negative tests alone can leave a boundary untested.
