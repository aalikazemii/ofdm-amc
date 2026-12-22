# 01 — The Big Picture: A Link-Level OFDM Simulator

## What is a link-level simulator?

A link-level simulator models **one point-to-point wireless link** — one transmitter, one channel, one receiver — at the physical layer. Instead of building hardware, everything is simulated numerically. Typical outputs are **BER** or **PER** curves versus **SNR** (`E_s/N_0` or `E_b/N_0`), together with performance metrics such as **goodput** and **spectral efficiency**.

In `ofdm-amc`, the goal is to demonstrate **adaptive modulation and coding (AMC)**: based on delayed feedback from the receiver, the transmitter selects the modulation for the next frame (QPSK, 16-QAM, or 64-QAM) so that the packet error rate stays below the target (`target_per`) while data throughput is maximised.

## The processing chain

```text
        Transmitter (TX)                     Channel                     Receiver (RX)
 ┌─────────────────────────┐      ┌──────────────────────┐      ┌──────────────────────────┐
 │ payload bits + CRC      │      │                      │      │ remove CP, unitary FFT   │
 │        ↓                │      │  h_l (taps)          │      │        ↓                 │
 │ M-QAM modulator (Gray)  │      │  y[n]=Σ h_l x[n-d_l] │      │ LS channel estimation    │
 │  → data symbols X       │ ───▶ │  + complex AWGN      │ ───▶ │  + interpolation         │
 │ grid layout: pilots+data│      │  (AR(1) across frames)│     │        ↓                 │
 │        ↓                │      │                      │      │ noise variance estimate  │
 │ unitary IFFT + CP       │      │                      │      │        ↓                 │
 │        ↓                │      │                      │      │ equalizer (ZF/MMSE)      │
 │ time-domain signal      │      │                      │      │  → X_hat and γ_k         │
 └─────────────────────────┘      └──────────────────────┘      │        ↓                 │
                                                                 │ hard demap + CRC         │
                                                                 │        ↓                 │
                                                                 │ effective CQI → LA policy │
                                                                 │  → feedback with delay d  │
                                                                 └──────────────────────────┘
```

Three ideas shape the entire repository:

1. **Everything is measured in REs (Resource Elements).** One RE is one subcarrier in one OFDM symbol. The grid is `[nSym][nFft]`, and the **data-RE ordering** is a convention every module must respect.
2. **The FFT is unitary** (C2): both forward and inverse transforms carry a `1/√N` factor. This gives Parseval's theorem and keeps the noise variance identical in time and frequency, so `σ² = 10^(−SNR/10)` is valid in both domains.
3. **Configuration is validated once at start-up** (`validate`, V1–V14). In the hot simulation loop there must be no allocation or exceptions; that is why `Workspace` is pre-allocated.

## What Phase 1 built and what Phase 2/3 add

| Area | Phase 1 (now, `v0.1-plan`) | Phase 2 / 3 (later) |
|---|---|---|
| Core types and conventions | `types.hpp`, `conventions.hpp` — complete | — |
| Deterministic RNG | `rng.hpp` — complete (each stream keyed by `(baseSeed, streamId)`) | Used at each SNR point |
| Configuration | JSON → `SimConfig`, V1–V14, `derive()` — complete | — |
| Unitary FFT | `makeFftEngine` backed by PocketFFT — complete (DP1) | — |
| Resource grid and pilots | `FrameLayout`, `pn9`, `pilotSequence` — complete | — |
| Channel | 3GPP PDP tables, `exponentialPdp`, `J0`, `rhoFromDoppler` — complete | `IChannel` (convolution, AR(1)) |
| Buffers | `Workspace` — complete | — |
| Frozen interfaces | All abstract interfaces declared (DP2) | Implementations |
| `LinkSimulator` | DI constructor + `Stages` + `PointResult` — complete | `runPoint()` (declared only) |
| QAM modulator | `IModulator` declared | `map`/`demapHard` |
| OFDM modulator | `IOfdmModulator`/`IOfdmDemodulator` declared | `buildGrid`/`modulate`/`demodulate` |
| Receiver | `IChannelEstimator`, `INoiseVarianceEstimator`, `IEqualizer` | Estimation/equalisation |
| Link adaptation | `FeedbackChannel` (implemented), `ICqiEstimator`, `ILinkAdaptationPolicy` (declared) | CQI and threshold policy |
| CLI | `ofdm_sim --config ... --describe/--validate-only` — complete | Simulation execution |

> **Phase boundary:** Phase 2/3 interfaces are **declared only**: `include/ofdm/phy/imodulator.hpp`, `iofdm.hpp`, `channel/ichannel.hpp`, `rx/*.hpp`, `link/icqi_estimator.hpp`, and `link/ilink_adaptation_policy.hpp` contain no function bodies (all are `= 0`). `LinkSimulator::runPoint` is also only declared and has no definition; calling it produces a linker error. The one exception is `FeedbackChannel`, implemented in Phase 1 because it only needs a `std::deque` and simple delay logic (tested by `Interfaces.FeedbackChannel*`).

## Modules and their correspondence to chain blocks

| Directory | Role in the chain | Key files |
|---|---|---|
| `core` | Numeric conventions, types, RNG, configuration, working memory | `types`, `conventions`, `rng`, `config`, `workspace` |
| `dsp` | Unitary Fourier transform | `ifft_engine`, `pocketfft_engine` |
| `phy` | Resource grid, pilots, modulation, OFDM | `frame_layout` (complete), `imodulator`/`iofdm` (declared) |
| `channel` | Channel model: PDP and time correlation | `pdp` (complete), `ichannel` (declared) |
| `rx` | Channel/noise estimation and equalisation | three interfaces (declared) |
| `link` | Feedback, CQI, adaptation policy | `feedback_channel` (complete), two interfaces (declared) |
| `sim` | Orchestrator and metrics | `metrics`, `link_simulator` |
| `src/main.cpp` | Command-line interface | `--describe`, `--validate-only` |

## Data flow across modules

```text
SimConfig ──loadConfig()──▶ ConfigPtr (shared_ptr<const SimConfig>)
     │
     ├──derive()──▶ Derived: F_s, T_frame, nPilot/nData/nNull, η, ρ, PerMod[]
     ├──FrameLayout(params)──▶ logicalIndex, activeBins, pilotPositions, dataPositions, nullBins, pilots
     └──Workspace(layout)──▶ txBits/rxBits, dataSymbols, txGrid/rxGrid, txTime/rxTime, ...

In Phase 2:
dataSymbols + pilotSymbols ──IOfdmModulator.buildGrid──▶ txGrid
txGrid ──IOfdmModulator.modulate (unitary IFFT + CP)──▶ txTime
txTime ──IChannel.apply + Rng.addCawgn──▶ rxTime
rxTime ──IOfdmDemodulator.demodulate (remove CP + unitary FFT)──▶ rxGrid
rxGrid ──IChannelEstimator.estimate──▶ channelEstimate
rxGrid ──INoiseVarianceEstimator.estimate──▶ σ̂²
Y,H ──IEqualizer.equalize──▶ equalized, postSnr
postSnr ──ICqiEstimator / ILinkAdaptationPolicy──▶ next Modulation (via FeedbackChannel)
```

## Why this structure?

- **Interface/implementation separation (dependency injection):** `LinkSimulator` receives every stage as a `Stages` bundle of `unique_ptr<I...>` (`include/ofdm/sim/link_simulator.hpp:22-32`). Thus tests can substitute stubs for the real algorithms (`tests/test_interfaces.cpp:39-117`), and in Phase 2 each component can be replaced independently.
- **Immutable configuration:** `ConfigPtr = std::shared_ptr<const SimConfig>` (`config.hpp:76`). No module can mutate settings mid-run; this simplifies multi-threading and eliminates "who changed this value?" bugs.
- **No allocation in the hot loop:** `Workspace` calls `assign` once for every vector in its constructor (`src/core/workspace.cpp:16-26`) and its accessors return `std::span` views, not copies.
- **Explicit options rather than guesses:** alternative models (MMSE, LMMSE, genie, fixed policy) are reserved in the schema and interfaces but not implemented in Phase 1; `validate` only checks that names belong to the allowed sets (V12/V13).
