# Phase 1: planning, architecture and foundation

| | |
|---|---|
| Project days | 1 to 5, planned effort 30 hours |
| Activities | WBS 1.1 to 1.5 |
| Decision point | DP1, Design Freeze: **passed** |
| Git tags | `v0.1-plan` (design), `v0.1-phase1` (closed) |

**Contents:** [Goal](#1-goal) · [Activities](#2-activities) · [Project plan](#3-project-plan) · [Decisions](#4-design-decisions) · [Parameters](#5-parameters) · [Configuration rules](#6-configuration-rules) · [Architecture](#7-architecture) · [Blocks](#8-implemented-blocks) · [Verification](#9-verification) · [Open points](#10-open-points-and-their-status)

## 1. Goal

Phase 1 had two goals: fix the design, and build a tested foundation for the code. At the end of the phase the program could read and check a configuration and print all system parameters. It could not simulate a transmission yet.

## 2. Activities

| WBS | Activity | Plan (h) | Result |
|---|---|---|---|
| 1.1 | Requirements and traceability | 5 | requirements linked to equations and tests |
| 1.2 | Theory review | 6 | [specification](specification.pdf) with all equations |
| 1.3 | Architecture, interfaces, SNR definition, configuration | 7 | 20 public headers, 2 configurations, 14 rules |
| 1.4 | Tools: Git, CMake, GoogleTest, FFT, CI | 5 | build system with 5 presets, 77 tests |
| 1.5 | Planning package | 7 | plan for 30 days |

## 3. Project plan

30 days, 200 hours: 177 hours of activities and 23 hours of reserve.

| Phase | Days | Content | Decision points |
|---|---|---|---|
| 1 | 1–5 | planning, architecture, environment | DP1 Design Freeze (Day 5) |
| 2 | 6–12 | OFDM link and channel models | DP2 Core PHY Verification (Day 12) |
| 3 | 13–19 | channel estimation, equalisation, adaptive modulation | DP3 Estimator Lock (Day 16), DP4 Algorithm Lock (Day 19) |
| 4 | 20–25 | validation, profiling, optimisation | DP5 Feature Freeze (Day 22), DP6 Parallelisation (Day 24) |
| 5 | 26–30 | final report and demonstration | DP7 Code Freeze (Day 27) |

## 4. Design decisions

After DP1, a change of these points needs an entry in the change log of [assumptions.md](assumptions.md).

| Decision | Reason |
|---|---|
| SNR is $E_s/N_0$ on one data subcarrier; noise variance $\sigma^2=10^{-\mathrm{SNR}/10}$ (SNR in dB) | one clear definition for all curves |
| FFT scaled by $1/\sqrt N$ in both directions | the noise variance is the same in time and frequency |
| Error target: PER ≤ 10 % for packets of 1040 bits on the EPA channel | basis for the choice of the modulation in Phase 3 |
| Each block behind an interface | a block can be replaced or tested alone |
| One random stream for each SNR value | the same seed always gives the same result |
| All configuration errors reported at the start | a long simulation cannot stop halfway |
| Buffers allocated once, before the frame loop | no memory allocation while frames are processed |
| PocketFFT instead of FFTW | permissive licence, headers only |

## 5. Parameters

Default configuration, [`configs/default.json`](../configs/default.json):

| Parameter | Value | Parameter | Value |
|---|---|---|---|
| FFT size $N$ | 256 | Sampling rate | 3.84 MHz |
| Subcarrier spacing | 15 kHz | Useful symbol time | 66.67 µs |
| Active subcarriers $K$ | 200 | Cyclic prefix | 18 samples (4.69 µs) |
| Pilots / data / empty bins | 25 / 175 / 56 | OFDM symbols per frame | 14 |
| Data symbols per frame | 2450 | Frame duration | 0.9990 ms |
| Share left for data $\eta$ | 0.8175 | Packet | 1024 + 16 CRC bits |

| Modulation | Bits per frame | Packets | Padding | Peak goodput | Peak spectral efficiency |
|---|---|---|---|---|---|
| QPSK | 4 900 | 4 | 740 | 4.100 Mb/s | 1.367 b/s/Hz |
| 16-QAM | 9 800 | 9 | 440 | 9.226 Mb/s | 3.075 b/s/Hz |
| 64-QAM | 14 700 | 14 | 140 | 14.351 Mb/s | 4.784 b/s/Hz |

**Example for QPSK.** One frame has 14 × 175 = 2450 data symbols with 2 bits each, so 4900 bits. This is enough for 4 packets of 1040 bits, and 740 bits remain as padding.

A smaller configuration, [`configs/demo.json`](../configs/demo.json) with $N=64$, is used for fast tests.

## 6. Configuration rules

The program rejects a wrong configuration with the number of the rule, for example `[V10]`. Unknown keys and wrong types are also rejected.

| Rule | Condition |
|---|---|
| V1 | FFT size at least 16 |
| V2 | number of active subcarriers is even and between 2 and $N-2$ |
| V3 | cyclic prefix between 0 and $N$ |
| V4 | at least one OFDM symbol per frame |
| V5 | pilot spacing at least 1, and at least two pilots per symbol |
| V6 | subcarrier spacing greater than 0 |
| V7 | payload is a positive multiple of 8 bits; CRC type is `crc16_ccitt` |
| V8 | at least one QPSK packet fits into a frame |
| V9 | channel type, delay profile, Doppler frequency and correlation are valid |
| V10 | the cyclic prefix is at least as long as the largest channel delay (unless `allow_isi` is set) |
| V11 | enough pilots for the channel: pilot spacing × (largest delay + 1) ≤ $N$ |
| V12 | known estimator, equaliser and noise estimation |
| V13 | valid settings of the adaptive modulation |
| V14 | valid SNR range and number of frames |

## 7. Architecture

The library `ofdm_core` contains the simulator. The programs `ofdm_sim` and `unit_tests` use it.

| Module | Content after Phase 1 |
|---|---|
| `core` | basic types, conventions, random numbers, configuration, buffers |
| `dsp` | FFT and inverse FFT |
| `phy` | frame layout and pilots; interfaces for modulation and OFDM |
| `channel` | delay profiles; interface of the channel |
| `rx` | interfaces for estimation and equalisation |
| `link` | feedback delay; interfaces for link quality and choice of the modulation |
| `sim` | error counters; simulator object |

The 20 public headers of this phase are frozen. Later phases add headers but do not change these.

## 8. Implemented blocks

Tags such as DFT-1 refer to the [specification](specification.pdf).

| Block | Files | What it does |
|---|---|---|
| FFT (DFT-1) | `dsp/ifft_engine.hpp`, `pocketfft_engine` | converts $N$ samples between time and frequency |
| Random numbers | `core/rng.hpp` | random bits and complex Gaussian noise, one stream per seed and SNR value |
| Configuration (V1–V14) | `core/config` | reads the JSON file, checks it, calculates all parameters |
| Frame layout (GRID-1, GRID-2) | `phy/frame_layout` | decides which bins carry data, pilots or nothing |
| Pilots (PN-1, PN-2) | `phy/frame_layout` | known QPSK symbols from the PN9 sequence, energy 1 |
| Delay profiles (CH-1, CH-2) | `channel/pdp` | converts the 3GPP tables EPA, EVA and ETU into delays in samples and powers with sum 1 |
| Buffers | `core/workspace` | memory for one frame, allocated once |
| Feedback delay (LA-5) | `link/feedback_channel.hpp` | delays the choice of the modulation by some frames |
| Metrics (MET-1 to MET-3) | `sim/metrics.hpp` | BER, PER, goodput, spectral efficiency |
| Command line | `src/main.cpp` | `--describe`, `--validate-only`; exit codes 0, 1 and 2 |

## 9. Verification

All checks were run on Ubuntu 24.04 with GCC 13.3.0 and Clang 18.1.3.

| Check | Result |
|---|---|
| Build from an empty folder, five presets, warnings as errors | no warnings |
| Automated tests | 77 of 77 in every preset |
| AddressSanitizer and UndefinedBehaviorSanitizer | nothing found |
| Headers compared with the design document | 20 of 20 agree |
| Parameters calculated again in Python | all agree |
| Errors put into the code on purpose | 7 of 7 found by the tests |

The seven errors were: wrong FFT scaling, wrong PN9 feedback, delays cut off instead of rounded, doubled noise power, two equal random streams, a missing rule number, and a wrong pilot amplitude. Repeat this check with `bash scripts/phase1/mutation_test.sh` (clean Git working tree needed).

## 10. Open points and their status

| Open at the end of Phase 1 | Status |
|---|---|
| CRC and packet functions had no header | done in Phase 2 |
| Python reference for each block | done in Phase 2 |
| Every sanitizer finding must fail a test | done in Phase 2 |
| New blocks for each SNR value | done in Phase 2 |
| CI on GitHub | workflow runs since the first push; see the [Actions page](https://github.com/aalikazemii/ofdm-amc/actions) |
| Feedback delay: `FeedbackChannel` must be created with $d-1$ | Phase 3 |
| SNR range in which the PER target is tested | decision needed before adaptive modulation in Phase 3 |
| Test coverage | not measured yet |

Next: [Phase 2](phase2.md).
