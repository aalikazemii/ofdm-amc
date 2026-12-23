> **SUPERSEDED DRAFT. Do not implement.** This plan will be replaced by
> `PHASE2_IMPLEMENTATION_BRIEF.md`. Known gaps: no DP3 AWGN-vs-theory gate, no channel reset per
> SNR point, feedback-delay off-by-one, Phase 3 stages required by the `LinkSimulator`
> constructor, unspecified padding/CRC bit API and QAM bit mapping.

# Phase 2 Implementation Plan (Draft)

**Predecessor:** Phase 1 – Design Freeze (complete, verified)
**Scope:** Implement the Phase 2 algorithms behind the frozen interfaces without changing any
Phase 1 public signature, convention, or golden value.

References: `OFDM-AMC-SPEC-001`, `PHASE1_IMPLEMENTATION_BRIEF.md` (frozen interfaces in §5,
normative conventions in §3), `docs/assumptions.md`.

---

## 1. Ground rules

1. Do not modify frozen headers under `include/ofdm/` except to add new headers if a later phase
   explicitly permits it. Implement the existing interfaces as-is.
2. Keep conventions C1–C10 and the validation rules V1–V14 unchanged.
3. Implement only the Phase 2 work packages listed below. Receiver estimation/equalisation, CQI and
   link adaptation stay unimplemented until Phase 3, except where a Phase 2 test needs an identity
   stub in tests.
4. Every new source file starts with a one-line purpose/spec-tag comment and compiles warning-free
   under `-Wall -Wextra -Wpedantic -Wconversion -Wshadow -Wnon-virtual-dtor -Werror` with
   GCC and Clang.
5. New tests use GoogleTest and preserve the existing 71-test suite. Add CLI/integration tests only
   where they verify a new deliverable.

---

## 2. Work packages

### WBS 2.1 – Utilities: CRC-16 and bit packing

**Deliverables**
- `src/core/crc.cpp` (plus internal header, e.g. `src/core/crc.hpp`):
  CRC-16/CCITT-FALSE with `poly=0x1021`, `init=0xFFFF`, no reflection, `xorout=0`.
  Reference check value `0x29B1` for `"123456789"` (already pinned in
  `ofdm::conv::kCrcCheck`).
- Bit/byte helpers if needed for packet framing (MSB-first, one bit per `uint8_t`, C6).

**Exit criteria**
- CRC unit test against `0x29B1` and a couple of independent vectors.
- Empty message returns `0xFFFF`.

### WBS 2.2 – Gray-mapped square QAM modulators

**Deliverables**
- `src/phy/qam.cpp`: one concrete class implementing `IModulator` for QPSK, 16-QAM, 64-QAM
  (or a shared helper plus thin classes), constructed from a `Modulation`.
- `makeModulator(Modulation)` factory returning `std::unique_ptr<IModulator>`.
- Mapping: square Gray-coded constellations, unit average energy
  (`avg |X|² = 1`, equivalently `qamEnergy(M) = 2(M−1)/3` before normalisation).
- `demapHard`: nearest-neighbour decision in Euclidean metric, accurate symbol-to-bit ordering
  matching `map`; input vectors sized to `bitsPerSymbol()` in/out.

**Exit criteria**
- Unit tests:
  - average energy equals 1 within `1e-15` for M ∈ {4, 16, 64};
  - noiseless `demapHard(map(bits)) == bits` exhaustively for all bit patterns for QPSK/16-QAM
    (and exhaustive or sampled for 64-QAM);
  - Gray property: every nearest-neighbour symbol pair differs by one bit;
  - golden constellation points (I/Q ±1/√2 for QPSK, etc.);
  - invalid bit lengths / empty buffers handled (documented behaviour: throw
    `std::invalid_argument`).

### WBS 2.3 – OFDM modulator

**Deliverables**
- `src/phy/ofdm_modulator.cpp`: implements `IOfdmModulator`.
  - `buildGrid`: place mapped data symbols into data REs in order
    `n = m·|D| + i` (grid row-major `[symbol][fft_bin]`, C1); place `pilotSequence(nPilot)` at
    `pilotPositions` in every symbol; leave all other (null) bins at zero.
  - `modulate`: per-symbol IFFT via injected `IFftEngine`, prepend cyclic prefix of length `N_CP`,
    write contiguous time-domain frame of `samplesPerFrame` samples using the existing
    `FrameLayout` dimensions.
  - Input buffers sized from config/workspace; reject mismatched sizes with
    `std::invalid_argument`.

**Exit criteria**
- Unit tests:
  - grid placement golden test on a small config (e.g. demo profile): pilot bins match
    `pilotSequence`, data order matches `n = m·|D| + i`, null bins zero;
  - time-domain frame length equals `N_sym * (N + N_CP)`;
  - CP of each symbol equals the last `N_CP` samples of that symbol;
  - FFT round-trip consistency: take a generated frame, remove CP, forward FFT, compare active
    bins to the grid within `1e-12`;
  - delayed copy (integer sample delay ≤ N_CP) does not cause inter-symbol interference.

### WBS 2.4 – OFDM demodulator

**Deliverables**
- `src/phy/ofdm_demodulator.cpp`: implements `IOfdmDemodulator`.
  - `demodulate`: for each symbol strip CP, apply forward FFT via injected `IFftEngine`, output the
    `N_sym × N_fft` (or active-bin) received grid expected by the frozen interface.

**Exit criteria**
- Unit tests:
  - ideal channel (identity) round-trips a modulated frame back to the transmitted grid and data
    symbols within `1e-12`;
  - known AWGN variance through the FFT maintains per-bin noise variance `σ²` (C3) within
    statistical tolerance;
  - output sizes validated; wrong input sizes throw `std::invalid_argument`.

### WBS 2.5 – TDL fading channel states and application

**Deliverables**
- `src/channel/tdl_channel.cpp`: concrete `IChannel` built from `SimConfig` (PDP name/taps,
  Doppler, `rho`, `allow_isi`) and `FrameLayout` sample rate `F_s = N·Δf`.
  - Generate sample-spaced tap weights per frame with correct per-tap powers from
    `samplePdp3gpp`/`exponentialPdp` and AR(1) inter-frame correlation
    `E[h_l(n+1) h_l(n)*] = rho · P_l` using the injected per-point `Rng` stream
    (`advanceFrame(Rng&)`).
  - Initial frame: complex Gaussian taps with variance `P_l` (circularly symmetric, C5).
  - Correlation across taps: independent complex Gaussian processes per tap with temporal
    correlation `rho = J0(2π f_D T_frame)` (derived in `derive()` or overridden by config).
  - `apply(x, y)`: linear convolution of time-domain frame with taps (zero initial state per
    frame, A-07); output frame length preserved (tail truncated/aliased only as specified by the
    post-FFT OFDM model); `frequencyResponse(H)` returns length-`N_fft` CFR at active/FFT bins
    used by later receiver stages.
  - `maxDelay()` matches `maxDelaySamples(channel, F_s)`.

**Exit criteria**
- Unit tests:
  - `maxDelay()` and tap count/positions match `test_pdp` golden PDPs;
  - statistical test over many frames: each tap's average power matches `P_l` and
    `|E[h(n+1) h(n)*]|/P_l` matches `rho` within Monte-Carlo tolerance (seeded);
  - AWGN channel type (type `"awgn"`) produces identity/zero-tap path with no distortion;
  - convolution of a known impulse produces exact taps at expected sample delays;
  - deterministic results for a fixed `(seed, streamId)`;
  - `allow_isi` validation path still rejects too-short CP only when false (V10).

### WBS 2.6 – Channel/OFDM integration check

**Deliverables**
- Ensure channel `apply`, OFDM modulator/demodulator, and `Workspace` buffers interoperate using
  the constructed `Stages` from a factory `makeStages(const SimConfig&, IFftEngine&, ...)`
  (internal factory used by `LinkSimulator`; public free function may be added in `src/` only
  unless header addition is explicitly approved).

**Exit criteria**
- Loopback test with AWGN channel and noiseless/no-fading: received grid equals transmitted grid
  for zero noise; with C3 noise variance, measured post-FFT noise variance on active bins equals
  `10^(-SNR_dB/10)` within tolerance.
- No unbounded memory allocations inside per-frame paths; `Workspace` reused.

### WBS 2.7 – `LinkSimulator::runPoint` orchestration

**Deliverables**
- `src/sim/link_simulator.cpp`: define `LinkSimulator::runPoint(snrDb, pointIndex)` according to
  the Phase 2 loop implied by the frozen interfaces:
  1. create per-point `Rng(baseSeed, pointIndex)` stream (C10) — note `Rng` seeds from
     `(baseSeed, streamId)`, so use `pointIndex` as stream id as designed in Phase 1;
  2. reset policy and channel states; determine sweep stopping conditions using
     `SweepParams` (`min_packet_errors`, `min_frames`, `max_frames`);
  3. for each frame: build bits/packets (with CRC-16 when implemented), choose modulation via
     policy/CQI path, map, `buildGrid`, `modulate`, channel `advanceFrame` + `apply`, add complex
     AWGN per C3 using `Rng::addCawgn`, demodulate, run receiver stages (Phase 3 placeholders may
     be identity in Phase 2 tests), demodulate/demap, count bit/packet errors with
     `LinkMetrics`, update policy/feedback delay;
  4. return `PointResult` with SNR, `LinkMetrics`, and per-modulation usage counts.
- Phase 2 must keep the build green even though receiver algorithm stages are Phase 3: define the
  orchestration only against the interfaces; integration tests may supply minimal test doubles.
- Phase 2 completion should also update `src/main.cpp` so running without flags no longer prints
  `(simulation engine: Phase 2, WBS 2.7)` (replace with actual sweep execution or the Phase 2 CLI
  contract when agreed).

**Exit criteria**
- Unit/integration tests for `runPoint` using stub receiver/channel components:
  - `pointIndex` reproducibility: identical config/seed/index yields bit-identical metrics;
  - different `pointIndex` values yield different RNG streams (no collision);
  - zero-noise AWGN returns BER = 0 for QPSK with perfect stubs;
  - `min_frames`/`max_frames` bounds respected; per-modulation usage counts sum to frames;
  - `LinkMetrics` accessors (`ber`, `per`, `goodputBps`, `spectralEfficiency`) behave per
    Phase 1 tests.
- `scripts/check_all.sh` stays green in debug, release, asan; add phase tests to the same build.

---

## 3. Suggested implementation order

1. WBS 2.1 CRC + 2.2 QAM (small, independent, unblocks bits/packets).
2. WBS 2.3/2.4 OFDM modulator/demodulator against `IFftEngine` (reuses DP1 FFT).
3. WBS 2.5 TDL channel using Phase 1 PDP/Bessel helpers.
4. WBS 2.6 AWGN integration test.
5. WBS 2.7 `runPoint` orchestration and CLI update.

---

## 4. Test and gate checklist for Phase 2

- [ ] Builds warning-free with `-DOFDM_WARNINGS_AS_ERRORS=ON` on GCC and Clang.
- [ ] `debug`, `release`, `asan` presets all 100 % green (71 existing tests + new tests).
- [ ] No changes to Phase 1 golden values or frozen header signatures.
- [ ] New tests deterministic (fixed seeds), no flaky statistical tolerances; document Monte-Carlo
      sample counts.
- [ ] No new third-party dependencies beyond the four pinned Phase 1 packages.
- [ ] Update `docs/PROJECT_FILES.md`, `docs/PHASE1_DOCUMENTATION.md` status note (or add
      `docs/PHASE2_DOCUMENTATION.md`) and `README.md` when Phase 2 lands.

---

## 5. Open decisions to confirm before coding Phase 2

- Exact `IOfdmModulator::buildGrid` / `modulate` buffer shapes are fixed by the frozen headers
  (verify against §5 of the brief before coding).
- Whether Phase 2 `runPoint` sweep uses only `threshold` policy with a fixed modulation fallback
  when `policy == "fixed"`; the frozen `ILinkAdaptationPolicy` interface should be honoured.
- How `LinkSimulator` obtains concrete `Stages` for the CLI (factory location and ownership) —
  Phase 1 leaves this open because `runPoint` is undefined.
