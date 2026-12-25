# Phase 2: OFDM link and channel models

| | |
|---|---|
| Project days | 6 to 12, planned effort 49 hours including 3 hours of reserve |
| Activities | WBS 2.1 to 2.9 |
| Decision point | DP2, Core PHY Verification: **passed** on 2026-12-23 |
| Git tag | `v0.2-core` |

**Contents:** [Goal](#1-goal) · [Scope](#2-scope) · [Activities](#3-activities) · [Signal chain](#4-signal-chain) · [Blocks](#5-blocks) · [Running a simulation](#6-running-a-simulation) · [Results](#7-results) · [Verification](#8-verification) · [Problems](#9-problems-and-solutions) · [Next phase](#10-open-points-and-next-phase)

## 1. Goal

Phase 2 builds the transmitter, the channel and the OFDM receiver, and proves that they are correct. The phase ends only if

- a transmission without noise has no bit errors,
- the BER in AWGN is within ±0.2 dB of theory for QPSK, 16-QAM and 64-QAM,
- the average channel gain is 1 within ±2 %.

## 2. Scope

| In Phase 2 | Later |
|---|---|
| packets with CRC, modulation, OFDM transmitter and receiver | channel estimation from pilots (Phase 3) |
| AWGN channel, fading channel | ZF and MMSE equalisers (Phase 3) |
| main loop, metrics, result files | adaptive modulation (Phase 3) |
| comparison with Python and with theory | full simulations and optimisation (Phase 4) |

## 3. Activities

| WBS | Activity | Plan (h) | New tests |
|---|---|---|---|
| 2.1 | Bit source, packets, CRC-16 | 4 | 21 |
| 2.2 | QPSK, 16-QAM and 64-QAM mapper and demapper | 7 | 15 |
| 2.3 | OFDM transmitter | 7 | 13 |
| 2.4 | OFDM receiver and loop-back | 5 | 15 |
| 2.5 | AWGN channel, SNR definition, overhead | 4 | 16 |
| 2.6 | Fading channel | 8 | 20 |
| 2.7 | Main loop, metrics, result files | 5 | 27 |
| 2.8 | AWGN validation, first runtime | 4 | 4 |
| 2.9 | Weekly report | 2 | – |

The project now has 208 tests: 77 from Phase 1 and 131 new ones.

**Way of working.** The C++ code and the Python reference were written with AI tools, in separate sessions, from written task descriptions. The owner planned the work, repeated the comparisons and checks on his own computer, and decided about every merge.

## 4. Signal chain

```mermaid
flowchart LR
  A[Random bits<br/>packets, CRC] --> B[QAM mapper]
  B --> C[Grid and pilots<br/>IFFT, cyclic prefix]
  C --> D[Channel<br/>AWGN or fading]
  D --> E[Remove prefix<br/>FFT]
  E --> F[QAM decision]
  F --> G[BER, PER<br/>goodput]
```

If the cyclic prefix is long enough, every subcarrier has only one complex factor:

$$Y_m[k]=H[k]\,X_m[k]+W_m[k]$$

$m$ is the OFDM symbol, $k$ the FFT bin, $H$ the channel and $W$ the noise with variance $\sigma^2$.

## 5. Blocks

Tags such as CRC-1 refer to the [specification](specification.pdf).

### 5.1 Packets and CRC (2.1)

Files: `phy/bit_source`, `phy/crc16`.

Each packet has 1024 random bits and a CRC-16/CCITT-FALSE of 16 bits. The unused bits of a frame are filled with random padding. The CRC value of the text `123456789` is `0x29B1`, the published check value.

### 5.2 Modulation (2.2)

Files: `phy/qam_modulator`.

Bits become points with Gray mapping, so neighbouring points differ in one bit. All constellations have average energy 1: the scaling factors are $1/\sqrt2$, $1/\sqrt{10}$ and $1/\sqrt{42}$. The receiver chooses the nearest point.

### 5.3 OFDM transmitter and receiver (2.3, 2.4)

Files: `phy/ofdm_modulator`, `phy/ofdm_demodulator`.

The transmitter puts data and pilots on the bins, applies the inverse FFT and copies the last 18 samples to the front as cyclic prefix. The receiver removes the prefix and applies the FFT.

### 5.4 AWGN channel (2.5)

Files: `channel/awgn_channel`, `core/rng.hpp`.

Complex Gaussian noise with variance $\sigma^2=10^{-\mathrm{SNR}/10}$ (SNR in dB) is added to every time sample. Because of the scaling of the FFT, the noise on each subcarrier has the same variance.

### 5.5 Fading channel (2.6)

Files: `channel/tdl_channel`, `channel/pdp`.

The received signal is the sum of several delayed copies. Each path has a random complex gain, which stays constant during one frame. From one frame to the next it changes with

$$h_l[f+1]=\rho\,h_l[f]+\sqrt{1-\rho^2}\,e_l[f],\qquad \rho=J_0(2\pi f_D T_f)$$

| Profile at 3.84 MHz | Delays (samples) | Powers |
|---|---|---|
| EPA | 0, 1, 2 | 0.991205, 0.006122, 0.002672 |
| EVA | 0, 1, 3, 4, 7, 10 | 0.411957, 0.490099, 0.029674, 0.048126, 0.015219, 0.004925 |

At 70 Hz, $\rho=0.9523$.

### 5.6 Main loop and results (2.7)

Files: `sim/link_simulator`, `sim/monte_carlo_runner`, `sim/result_writer`.

For every SNR value, frames are simulated until there are enough packet errors (`min_packet_errors`) and at least `min_frames` frames, or until `max_frames` is reached. The main loop already calls all blocks of the receiver. Simple placeholders in `src/sim/phase2_placeholders.hpp` stand in for the blocks of Phase 3.

## 6. Running a simulation

```sh
build/release/ofdm_sim --config configs/awgn_16qam.json
```

| File | Content |
|---|---|
| `<profile>.csv` | one line per SNR value: frames, bits, errors, BER, packets, PER with 95 % interval, goodput, spectral efficiency, frames per modulation |
| `<profile>_run.json` | configuration, program version, compiler, start time, duration, frames per second |

The same seed gives a byte-identical CSV file.

**Limit of this phase.** Only `channel.type = awgn` with `link_adaptation.policy = fixed` can be simulated. All other settings are rejected with a message.

## 7. Results

### 7.1 BER and PER in AWGN

![BER and PER in AWGN](images/awgn_ber_per.png)

| Modulation | SNR range | Points | Frames | Largest difference from theory | Frames per second |
|---|---|---|---|---|---|
| QPSK | 2 to 13 dB | 12 | 23 341 | 0.074 dB | 4102 |
| 16-QAM | 7 to 20 dB | 14 | 14 736 | 0.026 dB | 3944 |
| 64-QAM | 12 to 26 dB | 15 | 8 669 | 0.043 dB | 3757 |

Some points in numbers:

| Modulation | SNR | BER theory | BER simulation | PER theory | PER simulation |
|---|---|---|---|---|---|
| QPSK | 8 dB | 6.004e-3 | 5.900e-3 | 0.9981 | 0.9938 |
| QPSK | 12 dB | 3.430e-5 | 3.249e-5 | 0.0351 | 0.0335 |
| 16-QAM | 15 dB | 4.465e-3 | 4.448e-3 | 0.9905 | 0.9900 |
| 16-QAM | 19 dB | 2.522e-5 | 2.397e-5 | 0.0259 | 0.0246 |
| 64-QAM | 21 dB | 4.185e-3 | 4.175e-3 | 0.9872 | 0.9882 |
| 64-QAM | 25 dB | 3.040e-5 | 3.291e-5 | 0.0311 | 0.0342 |

### 7.2 Transmission without noise

| Channel | Bits | Errors |
|---|---|---|
| ideal | 28 million | 0 |
| EPA and EVA (division by the known channel, in the test only) | 56 million | 0 |

If the cyclic prefix is too short for the channel (4 samples on EVA), about 0.4 % of the 64-QAM bits are wrong. This is expected and shows that the prefix is needed.

### 7.3 Fading channel

| Profile | Lowest average gain of a bin | Highest |
|---|---|---|
| EPA | 1.003 | 1.004 |
| EVA | 0.992 | 1.003 |

## 8. Verification

### 8.1 Comparison with Python

A second, independent version in Python (`python/ofdmlab/`) calculates the same blocks. It uses the same random numbers, so bits and error counters must be equal. Decimal values must agree within a relative error of 1e-9.

| Activity | Values compared | Largest relative error |
|---|---|---|
| 2.1 bits, packets, CRC | 673 lines | exact |
| 2.2 modulation | 2 337 lines | 2.2e-16 |
| 2.3 transmitter | 12 408 lines | 8.1e-16 |
| 2.4 receiver | 15 873 lines | 1.4e-15 |
| 2.5 AWGN | 8 131 lines | 1.1e-15 |
| 2.6 fading channel | 9 465 lines | 8.1e-16 |
| 2.7 complete simulations | 11 SNR values | counters exact |

Repeat a comparison with, for example, `scripts/phase2/compare_2_3.sh`.

### 8.2 Decision point DP2

| | Criterion | Result |
|---|---|---|
| G1 | modulation correct | pass |
| G2 | no errors without noise; errors with a short prefix | pass |
| G3 | AWGN within ±0.2 dB of theory | pass, 0.074 dB |
| G4 | average channel gain 1 ± 2 % | pass |
| G5 | all comparisons with Python agree | pass |
| G6 | five presets, no warnings, no sanitizer findings | pass, 208 of 208 tests |
| G7 | same seed, same file | pass |
| G8 | the 20 frozen headers are unchanged | pass |
| G9 | runtime measured | pass, 3990 frames per second |

Measured on commit `e50f832`. Repeat all checks with `scripts/phase2/dp2_gate.sh`. The original result files are in the tag `v0.2-core`, folder `docs/reports/dp2/`.

## 9. Problems and solutions

| Problem | Solution |
|---|---|
| Undefined behaviour did not stop a test | compiler option added; every finding is now an error |
| The additional PER check was too strict close to PER = 1 | margin of four standard deviations added before the final run; the BER limit did not change |
| The gate script printed an extra line | wrong variable name corrected, gate repeated with the same results |
| The progress output changed its number format | corrected in 2.8; no effect on results |

## 10. Open points and next phase

- The SNR range in which PER ≤ 10 % is tested must be decided. On EPA the target cannot be reached at low SNR, because even QPSK fails in deep fades.
- The test coverage has not been measured.

Phase 3 replaces the placeholders one after another: known channel as reference, channel estimation from pilots, ZF and MMSE equalisers, and adaptive modulation.

Back: [Phase 1](phase1.md) · [Overview](../README.md)
