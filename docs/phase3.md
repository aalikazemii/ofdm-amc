# Phase 3: Channel estimation, equalisation and adaptive modulation

| | |
|---|---|
| Project days | 13 to 19, planned effort 45 hours including 8 hours of reserve |
| Activities | WBS 3.1 to 3.7 |
| Decision points | DP3, Estimator Lock: **passed** on 2026-12-26; DP4, Algorithm Lock: **passed** on 2026-12-26 |

**Contents:** [Goal](#1-goal) · [Scope](#2-scope) · [Activities](#3-activities) · [Signal chain](#4-signal-chain) · [Blocks](#5-blocks) · [Running a simulation](#6-running-a-simulation) · [Results](#7-results) · [Verification](#8-verification) · [Problems](#9-problems-and-solutions) · [Next phase](#10-limits-and-next-phase)

## 1. Goal

Phase 3 completes the receiver and closes the control loop: the simulator estimates the channel from pilots, removes its effect, measures the quality of the link, and selects QPSK, 16-QAM or 64-QAM for a later frame. The phase ends only if

- the BER in Rayleigh fading agrees with theory, and channel estimation costs at most 3.5 dB,
- the adaptive link loses at most 10 % of the packets in the agreed SNR range,
- its goodput is at least 95 % of the best fixed modulation,
- the hysteresis removes at least 30 % of the modulation changes on a slow channel.

## 2. Scope

| In Phase 3 | Not in this project phase |
|---|---|
| perfect channel knowledge as reference | LMMSE estimation (optional extension) |
| LS estimation from pilots with linear interpolation | interpolation in time, better interpolation methods |
| ZF, MMSE and unbiased MMSE equaliser | soft decisions, channel coding, several antennas |
| effective SNR, thresholds, hysteresis, feedback delay | automatic correction of the margin during operation |
| adaptive against fixed modulation | parallel simulation and optimisation (Phase 4) |

## 3. Activities

| WBS | Activity | Plan (h) | New tests |
|---|---|---|---|
| 3.1 | Perfect channel knowledge as reference | 3 | 6 |
| 3.2 | LS estimation, linear interpolation | 7 | 9 |
| 3.3 | Noise variance, ZF and MMSE equaliser | 6 | 17 |
| 3.4 | Tests of estimation and equalisation, DP3 | 5 | 1 |
| 3.5 | Adaptive modulation | 9 | 30 |
| 3.6 | Adaptive against fixed modulation, DP4 | 5 | – |
| 3.7 | Weekly report, documentation | 2 | – |

The project now has 271 tests, 63 more than at the end of Phase 2 (removed placeholder tests are subtracted).

**Way of working.** As in Phase 2, the C++ code and the Python reference were written with AI tools, in separate sessions, from written task descriptions. The owner planned the work, repeated the comparisons and checks on his own computer, and decided about every merge.

## 4. Signal chain

```mermaid
flowchart LR
  A[Bits, QAM mapper] --> B[OFDM transmitter]
  B --> C[Fading channel<br/>and noise]
  C --> D[OFDM receiver]
  D --> E[LS estimation<br/>noise variance]
  E --> F[Equaliser]
  F --> G[QAM decision<br/>BER, PER, goodput]
  E --> H[Effective SNR]
  H --> I[Thresholds<br/>hysteresis]
  I -->|delay of d frames| A
```

## 5. Blocks

Tags such as EST-1 refer to the [specification](specification.pdf).

### 5.1 Channel estimation (3.1, 3.2)

Files: `rx/perfect_csi_estimator`, `rx/ls_pilot_estimator`.

LS divides the received pilots by the known pilots. The values between two pilots are calculated with a straight line; at the edges the last line is continued. With a pilot spacing of 8, noise contributes 0.706 times the noise variance to the estimation error. The straight line adds an error that does not depend on the noise: 1.3e-6 on EPA and 2.2e-3 on EVA.

### 5.2 Noise variance (3.3)

Files: `rx/noise_estimators`.

The 56 unused bins of each symbol contain only noise. Their average power over 14 symbols is the noise variance, with a relative standard deviation of 3.6 % per frame.

### 5.3 Equalisers (3.3)

Files: `rx/equalizers`.

| Equaliser | Factor for each subcarrier | Use |
|---|---|---|
| ZF | $\hat H^\ast/\lvert\hat H\rvert^2$ | default |
| MMSE | $\hat H^\ast/(\lvert\hat H\rvert^2+\hat\sigma^2)$ | reference; shrinks the constellation |
| unbiased MMSE | MMSE divided by its average gain | same decisions as ZF |

With one factor per subcarrier, the unbiased MMSE and ZF give the same points, so MMSE has no advantage here. The simulation confirms this bit by bit.

### 5.4 Quality of the link (3.5)

Files: `link/qam_ber`, `link/effective_snr_estimator`.

The subcarriers of one frame have different SNR values, and the weak ones cause most errors. The plain average hides them. The **effective SNR** is therefore calculated in two steps: average the *bit error rates* of all data subcarriers, then find the SNR at which an AWGN channel has the same bit error rate.

| Example for 16-QAM | Plain average | Effective SNR |
|---|---|---|
| half of the subcarriers 10 dB, half 20 dB | 17.4 dB | 11.9 dB |

### 5.5 Choice of the modulation (3.5)

Files: `link/threshold_policy`, `link/fixed_policy`.

A PER of 10 % for 1040 bits needs a BER of 1.01e-4. This gives the required SNR. A margin of 3 dB covers estimation errors and the feedback delay.

| | QPSK | 16-QAM | 64-QAM |
|---|---|---|---|
| required SNR in AWGN | 11.40 dB | 18.22 dB | 24.29 dB |
| threshold with 3 dB margin | 14.40 dB | 21.22 dB | 27.29 dB |

1. **Up** to the highest modulation whose threshold plus 1 dB (hysteresis) is reached.
2. Otherwise **stay**, if the present modulation still reaches its threshold.
3. Otherwise **down** to the highest modulation that reaches its threshold, or QPSK.

The decision after frame $f$ is used in frame $f+d$, with $d=1$ by default. The first $d$ frames use QPSK. With $d=0$, a genie knows the channel of the present frame; this is a reference, not a real system.

## 6. Running a simulation

```sh
build/release/ofdm_sim --config configs/default.json
```

| Key | Values |
|---|---|
| `receiver.estimator` | `perfect`, `ls_linear` |
| `receiver.equalizer` | `zf`, `mmse`, `mmse_unbiased` |
| `receiver.noise_variance` | `genie`, `null_bins` |
| `link_adaptation.policy` | `fixed`, `threshold` |
| `link_adaptation.feedback_delay_frames` | 0 (genie) to 10 |

With adaptive modulation, about 650 frames per second are simulated (3500 with a fixed modulation). Most of the additional time is the exact calculation of the bit error rates.

## 7. Results

All results use the default configuration unless stated otherwise: 256 bins, 200 active subcarriers, pilot spacing 8, LS estimation, ZF, margin 3 dB, hysteresis 1 dB, delay of 1 frame. The SNR is the mean over the fading.

### 7.1 Channel estimation

![Mean squared error of the LS channel estimate](images/estimation_error.png)

| QPSK, EPA | 0 dB | 10 dB | 20 dB | 30 dB |
|---|---|---|---|---|
| BER, perfect knowledge, theory | 2.113e-1 | 4.356e-2 | 4.926e-3 | 4.993e-4 |
| BER, perfect knowledge, simulation | 2.114e-1 | 4.400e-2 | 4.758e-3 | 4.818e-4 |
| BER, LS, theory | 2.893e-1 | 6.985e-2 | 8.338e-3 | 8.516e-4 |
| BER, LS, simulation | 2.889e-1 | 7.022e-2 | 8.067e-3 | 8.237e-4 |

- LS estimation costs **2.30 dB** at a BER of 1e-3 (theory 2.32 dB, limit 3.5 dB).
- On EVA, the error of the straight line limits the estimate at high SNR. A pilot spacing of 4 reduces this error by a factor of 16, but fewer data subcarriers remain.
- ZF and unbiased MMSE give the same bit errors. Plain MMSE gives 3 to 6 % more bit errors, a loss of 0.11 to 0.25 dB.

### 7.2 Safety margin

The margin was chosen before the final test, with other random numbers. Rule: the smallest margin with a PER of at most 9.5 % at every point.

| Margin | 25 dB | 27.75 dB | 30.5 dB | 33.25 dB | 36 dB |
|---|---|---|---|---|---|
| 1 dB | 19.00 % | 15.62 % | 12.41 % | 9.20 % | 6.42 % |
| 2 dB | 12.69 % | 11.77 % | 9.63 % | 7.23 % | 5.90 % |
| **3 dB** | **8.84 %** | **7.88 %** | **6.81 %** | **6.27 %** | **5.02 %** |
| 4 dB | 7.07 % | 5.50 % | 4.79 % | 4.43 % | 3.98 % |

### 7.3 Adaptive against fixed modulation

![Goodput of the adaptive link and of the fixed modulations](images/adaptive_goodput.png)

Main test on EPA at 70 Hz: eight independent simulations of 10 000 frames at each point.

| SNR | PER adaptive | 95 % interval | Goodput adaptive | Best fixed modulation | Ratio |
|---|---|---|---|---|---|
| 25 dB | 9.02 % | 8.71 to 9.33 % | 6.83 Mb/s | 6.66 Mb/s (16-QAM) | 102.6 % |
| 27.75 dB | 8.11 % | 7.92 to 8.30 % | 8.56 Mb/s | 7.66 Mb/s (16-QAM) | 111.8 % |
| 30.5 dB | 7.21 % | 6.94 to 7.49 % | 10.20 Mb/s | 9.88 Mb/s (64-QAM) | 103.2 % |
| 33.25 dB | 6.07 % | 5.72 to 6.42 % | 11.46 Mb/s | 11.64 Mb/s (64-QAM) | 98.4 % |
| 36 dB | 4.97 % | 4.83 to 5.10 % | 12.35 Mb/s | 12.69 Mb/s (64-QAM) | 97.3 % |

No single fixed modulation is good everywhere, and the adaptive link does not need to know the mean SNR in advance. Above about 33 dB, fixed 64-QAM has a slightly higher goodput, but it loses 11 to 20 % of the packets, while the adaptive link loses 5 to 6 %.

![Packet error rate of the adaptive link and of the fixed modulations](images/adaptive_per.png)

**Lower limit of the SNR.** Below about 24 dB the target of 10 % is not met. At 21 dB, the adaptive link loses 13.8 % of the packets, and fixed QPSK, the most robust modulation, 16.3 %. The reason is the channel: in a deep fade no modulation of this project works. For this reason the target is tested from 25 to 36 dB.

![Share of the modulations](images/adaptive_modulation.png)

### 7.4 Hysteresis

| Changes for each 1000 frames | SNR | Without hysteresis | With 1 dB | Fewer changes |
|---|---|---|---|---|
| slow channel, 10 Hz | 20 dB | 19.8 | 2.6 | 86.9 % |
| | 25 dB | 36.2 | 10.9 | 69.9 % |
| | 30 dB | 38.7 | 16.4 | 57.7 % |
| fast channel, 70 Hz | 20 dB | 98.0 | 56.5 | 42.4 % |
| | 25 dB | 225.8 | 155.7 | 31.1 % |
| | 30 dB | 261.0 | 218.7 | 16.2 % |

At 70 Hz the channel really changes from frame to frame. Most changes of the modulation are then necessary, and the hysteresis should not remove them.

### 7.5 Feedback delay and channel knowledge

PER and goodput (Mb/s) on EPA at 70 Hz:

| SNR | No delay (genie) | 1 frame | 2 frames | 1 frame, perfect channel knowledge |
|---|---|---|---|---|
| 24 dB | 6.9 %, 6.49 | 9.1 %, 6.38 | 12.6 %, 6.02 | 4.5 %, 6.72 |
| 30 dB | 2.6 %, 10.64 | 7.1 %, 10.05 | 10.6 %, 9.55 | 2.8 %, 10.66 |
| 36 dB | 0.9 %, 12.94 | 4.8 %, 12.38 | 6.5 %, 12.15 | 2.6 %, 12.69 |

A delay of one frame costs about 5 to 8 % of the goodput at the points of the main test. With two frames, a margin of 3 dB is not enough at 24 and 30 dB.

### 7.6 Effective SNR against the plain average

| Channel | SNR | PER, effective SNR | PER, plain average | Goodput, effective SNR | Goodput, plain average |
|---|---|---|---|---|---|
| EPA | 25 dB | 9.0 % | 10.9 % | 6.85 Mb/s | 7.19 Mb/s |
| EPA | 30 dB | 7.3 % | 9.6 % | 10.00 Mb/s | 10.31 Mb/s |
| EVA, spacing 4 | 25 dB | 36.1 % | 68.2 % | 2.83 Mb/s | 2.45 Mb/s |
| EVA, spacing 4 | 30 dB | 20.1 % | 69.2 % | 4.36 Mb/s | 3.37 Mb/s |

EPA is almost flat, so both measures choose similar modulations; the plain average is a little more daring. On EVA the subcarriers are very different. The plain average then chooses modulations that are much too fast, and the effective SNR is clearly better.

### 7.7 EVA

On EVA, the target of 10 % is not met at any tested SNR value up to 36 dB. Every packet covers many subcarriers, and without channel coding one weak subcarrier is enough to lose it.

| Adaptive link on EVA | 24 dB | 30 dB | 36 dB |
|---|---|---|---|
| pilot spacing 8: PER, goodput | 44.3 %, 2.45 Mb/s | 40.4 %, 3.54 Mb/s | 57.0 %, 3.71 Mb/s |
| pilot spacing 4: PER, goodput | 41.5 %, 2.51 Mb/s | 20.7 %, 4.37 Mb/s | 16.3 %, 6.50 Mb/s |

With a spacing of 8, the PER **rises** again at high SNR. The error of the straight line between the pilots is then larger than the noise, but the noise estimate from the unused bins cannot see it. The link believes that the channel is better than it is. With a spacing of 4 this effect is much smaller.

## 8. Verification

### 8.1 Comparison with Python

Same method as in Phase 2: same random numbers, equal counters and decisions, decimal values within a relative error of 1e-9.

| Activity | Values compared | Complete simulations |
|---|---|---|
| 3.1 perfect knowledge | 5 268 lines | – |
| 3.2 LS estimation | 24 584 lines | – |
| 3.3 noise variance, equalisers | 30 331 lines | 6, counters exact |
| 3.5 adaptive modulation | 2 670 lines | 8, counters exact, same modulation in every frame |

### 8.2 Search for undetected errors

Eight errors were put into the code of 3.5 on purpose, for example a feedback that is one frame late, or a threshold without the CRC bits. The tests found seven. The missing one, a policy that is not reset at a new SNR value, led to one new test; after that, all eight were found.

### 8.3 Decision point DP3, Estimator Lock

Measured on commit `dacda89`. Repeat with `scripts/phase3/dp3_gate.sh`.

| | Criterion | Result |
|---|---|---|
| G1 | BER with perfect knowledge within ±10 % of theory | pass, largest difference 3.5 % (EPA), 2.1 % (EVA) |
| G2 | average channel gain, correlation between frames | pass |
| G3 | LS error falls by 10 ± 1 dB for each 10 dB | pass, -9.99, -10.00, -9.99 dB |
| G4 | loss of LS at most 3.5 dB | pass, 2.30 dB |
| G5 | ZF and unbiased MMSE give the same bits | pass |
| G6 | finite results for very small channel values | pass |
| G7 | loss of plain MMSE documented | pass, 0.11 to 0.25 dB |
| G8 | all comparisons with Python agree | pass |
| G9 | five presets, no warnings, no sanitizer findings | pass |
| G10 | AWGN results of Phase 2 unchanged | pass |

### 8.4 Decision point DP4, Algorithm Lock

Measured on commit `d80ddd8`. Repeat with `scripts/phase3/dp4_gate.sh`.

| | Criterion | Result |
|---|---|---|
| G1 | PER at most 10 %, upper limit of the interval 12 %, EPA 70 Hz, 25 to 36 dB | pass, 9.02 %, interval up to 9.33 % |
| G2 | goodput at least 95 % of the best fixed modulation | pass, 97.3 % |
| G3 | hysteresis: at least 30 % fewer changes, EPA 10 Hz | pass, 57.7 % |
| G4 | genie without delay not worse than a delay of 1 frame | pass, 104.8 % |
| G5 | results below 25 dB reported | pass |
| G6 | EVA and quality measures reported | pass |
| G7 | all comparisons with Python agree | pass |
| G8 | five presets, no warnings, no sanitizer findings | pass, 271 of 271 tests |
| G9 | same seed, same file; AWGN results unchanged | pass |

From DP4 on, the thresholds, the margin of 3 dB, the hysteresis of 1 dB and the effective SNR as quality measure are fixed.

## 9. Problems and solutions

| Problem | Solution |
|---|---|
| The planned margin of 2 dB is too small with LS estimation (PER 12.7 % at 25 dB) | calibration with separate random numbers; margin 3 dB |
| The roadmap gave no SNR range for the PER target and no channel speed for the 30 % rule | ranges fixed before the final test and recorded in [assumptions.md](assumptions.md); results outside are reported |
| The usual interval for the PER assumes independent packets and is too narrow in fading | interval from eight independent simulations |
| One error put into the code on purpose was not found by any test | additional test |

## 10. Limits and next phase

- The target is met on EPA from about 24 dB, not on EVA. Channel coding or several antennas would be necessary; both are outside this project.
- The interpolation error is not part of the quality measure (section 7.7). The small configuration `configs/demo.json` has the same effect at high SNR. Phase 4 changed the channel of this configuration for this reason.
- The test coverage has not been measured.

Phase 4 runs the full set of simulations, measures where the time is spent, and makes at least one justified optimisation. The calculation of the bit error rates is the first candidate.

Back: [Phase 2](phase2.md) · [Overview](../README.md)
