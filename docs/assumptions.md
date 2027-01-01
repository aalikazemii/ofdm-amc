# Assumptions and conventions (baseline: Design Freeze, Day 5)

Normative source: OFDM-AMC-SPEC-001. After Day 5, any change requires a row in the
Change Log below and an entry in the next weekly report.

## Conventions (C1-C10)
- C1 Zero-based indices. Frame grids are row-major [symbol][fft_bin].
- C2 Unitary DFT: forward and inverse both scaled by 1/sqrt(N). Parseval holds, and white noise
  has the same variance in time and frequency.
- C3 SNR = Es/N0 per data subcarrier; E|X|^2 = 1; sigma^2 = 10^(-SNR_dB/10) per time sample and
  per subcarrier. Time-domain SNR is (K/N)*Es/N0 because N-K bins are empty.
- C4 All constellations and the pilot sequence have unit average energy (pilots: |c|^2 = 1 exactly).
- C5 Complex noise CN(0, s2): real and imaginary parts each N(0, s2/2).
- C6 Bits MSB-first, one bit per uint8_t.
- C7 CRC-16/CCITT-FALSE (poly 0x1021, init 0xFFFF, no reflection, xorout 0, check 0x29B1).
- C8 SI units; dB = 10*log10 of power ratios.
- C9 Rounding half away from zero (std::lround).
- C10 One RNG stream per (seed, SNR point) via std::seed_seq; never seed + index.

## SNR axis
- All curves are plotted against Es/N0 per data subcarrier (C3).
- Eb/N0 = Es/N0 - 10*log10(log2 M) dB, per transmitted bit (CRC and padding bits included).
- The SNR axis does not include pilot or CP overhead; those appear in goodput and spectral
  efficiency (eta) only.

## Frame layout (default profile)
- N = 256, delta f = 15 kHz, F_s = 3.84 MHz, CP = 18 samples (4.69 us), 14 symbols/frame,
  T_frame = 14 * 274 / 3.84 MHz = 0.99896 ms.
- K = 200 active subcarriers (l = -100..-1, +1..+100), DC + 55 guard = 56 null bins.
- Comb pilots every 8th active subcarrier in every symbol: 25 pilots, 175 data subcarriers.
- Data resource elements per frame: 14 * 175 = 2450.
- Pilots: PN9 QPSK sequence, identical in every symbol and frame.

## Overhead
- eta = (175/200) * (256/274) = 0.8175 (pilots 12.5 %, CP 6.57 %).
- Packets: 1024 payload + 16 CRC = 1040 bits; packets/frame = floor(2450*log2(M)/1040) = 4 / 9 / 14.
- Peak goodput = packets * 1024 / T_frame = 4.100 / 9.226 / 14.351 Mb/s;
  peak SE over the occupied 3 MHz (K * delta f) = 1.367 / 3.075 / 4.784 b/s/Hz.

## Channel
- 3GPP TS 36.104 EPA/EVA/ETU, sample-spaced at F_s: d = lround(tau * F_s), co-located taps merged
  (linear powers summed), powers normalised to sum 1.
- Largest delay d_max at 3.84 MHz: EPA 2, EVA 10, ETU 19 samples.
- CP = 18 covers EPA and EVA. ETU needs N_CP >= 19, so the default profile rejects ETU (rule V10).
  ETU is not part of the MVP sweeps; if pursued (stretch), it runs from a separate profile with
  N_CP >= 19, and its eta and peak goodput are reported separately.
- Inter-frame correlation rho = J0(2 pi f_D T_frame): 0.99975 (5 Hz), 0.95232 (70 Hz),
  0.29171 (300 Hz).
- Demo profile uses an exponential PDP (2 taps, decay 0.5 samples).

## Link adaptation defaults (fixed at DP1)
- target_per = 0.10 on 1040-bit packets; margin_db = 3.0; hysteresis_db = 1.0;
  feedback_delay_frames = 1 (the decision made after frame f is applied to frame f + 1).
- The margin is the smallest of 1, 2, 3 and 4 dB whose PER is at most 9.5 % at every
  calibration point on EPA at 70 Hz (800,000 frames, separate seeds from the final test).

## Adaptive modulation
- The inverse of `f_M`, `qamSnrDbForBer`, is always between -30 and 50 dB.
- With `feedback_delay_frames = 0` the genie selects the modulation of frame `f` from the
  true channel at the 175 data subcarrier positions before that frame is sent.
- `switches` counts the changes of modulation between consecutive frames. With `d = 0` the
  first frame has no predecessor; with `d >= 1` the change decided after a frame is counted
  when it enters the feedback queue, including the decision after the last frame.

## Receiver, special cases
With `P = |H|^2`, noise variance `v` and `floor = receiver.zf_floor` (default `1e-12`):
- ZF denominator lower limit: `max(P, floor)`.
- MMSE denominator lower limit: `D = max(P + v, floor)`.
- Unbiased MMSE denominator lower limit: `max(P, floor)` (after multiplying the MMSE result by `D`).
- Post-equalisation SNR noise lower limit: `gamma = P / max(v, 1e-30)`.

## Modelling assumptions
A-01 Perfect time/frequency synchronisation.
A-02 No RF impairments (no CFO, phase noise, IQ imbalance, PA non-linearity).
A-03 Block fading within a frame. Consequence: no inter-carrier interference is modelled; Doppler
     acts only through the inter-frame correlation rho. Estimated ICI for time-varying fading
     would be about -41 dB at 70 Hz and -29 dB at 300 Hz, below the uncoded error floor of interest.
A-04 AR(1) evolution between frames, rho = J0(2 pi f_D T_frame).
A-05 Sample-spaced taps (delays rounded to the sample grid, C9).
A-06 Each frame is propagated from a zero channel state; the convolution tail is discarded.
A-07 Equal pilot/data power; one modulation per frame.
A-08 Uncoded transmission, no HARQ.
A-09 Error-free decision feedback with a delay of d frames.
A-10 SISO.
A-11 Identical pilots in every symbol.
A-12 Error target PER <= 10 % on 1040-bit packets, evaluated on EPA.
A-13 Uncoded packets on EVA reach PER <= 10 % only at very high SNR (about 34 dB in the
     pre-study), so EVA (and ETU, if run) report goodput and an outage region rather than
     target compliance.

## Change Log
| Day | Item | Change | Reason | Impact |
|---|---|---|---|---|
| 5 | - | Baseline | Design Freeze (DP2) | - |
| 5 | assumptions.md | Added C1/C4/C8, SNR axis, channel and LA sections, A-13; reworded EVA statement | Phase 1 closeout review | Documentation only; no value or rule changed |
| 2026-12-22 | docs | Specification Rev. 1.3, Phase 1 completion report Rev. 2.0 and planning package Rev. 1.0 added; old report archived under `docs/archive/phase1`; no change to interfaces, parameters or equations | Phase 1 documentation finalization | Documentation only |
| 2026-12-23 | src/main.cpp | Removed the old CLI note `(simulation engine: Phase 2, WBS 2.7)`; `ofdm_sim --config FILE` without `--describe` or `--validate-only` now runs the simulation and writes the CSV and JSON result files | Activity 2.7 planned CLI change | CLI output and default run behaviour only; no convention, parameter or equation changed |
| 2026-12-25 | docs | Documentation reduced to `assumptions.md`, `phase1.md`, `phase2.md` and the specification (PDF); test list moved to `tests/README.md`; earlier documents remain in the tag `v0.2-core` | Clean public repository | Documentation only |
| 2026-12-25 | Receiver | Lower limits of the equalisers and of the noise variance fixed | Cases left open by the specification | No effect on the results of Phase 2 |
| 2026-12-26 | Link adaptation | Decisions before activity 3.5: (D1) PER <= 10 % is tested on EPA, 70 Hz, at mean SNR 25 to 36 dB; below 25 dB, PER, goodput and outage are reported; (D2) the starting margin is 3 dB, and the final margin comes from a calibration with separate seeds: smallest of 1, 2, 3, 4 dB with PER <= 9.5 % at every point; (D3) the 30 % rule for the hysteresis is tested on EPA, 10 Hz, at 20, 25 and 30 dB | In deep fades even QPSK fails; no adaptation can meet the target at low mean SNR | Acceptance criteria of DP4; proposed values, answer of the supervisor open |
| 2026-12-26 | Link adaptation | Calibrated `margin_db` in `configs/default.json` set to 3.0 dB: largest PER 8.84 % at 25 dB for 3 dB, against 12.69 % for the next smaller margin of 2 dB; the default in the header stays 2.0 because headers are frozen | Activity 3.5 calibration, smallest margin with PER <= 9.5 % at every point | Only the default configuration's margin changes; no rule or equation changed |
| 2026-12-26 | Link adaptation | Test ranges of AC-8 fixed as proposed in D1 and D3: PER <= 10 % on EPA, 70 Hz, at mean SNR 25 to 36 dB; 30 % fewer modulation changes on EPA, 10 Hz, at 20, 25 and 30 dB. Results outside these ranges are reported without a limit | Below about 24 dB even fixed QPSK loses more than 10 % of the packets; at 70 Hz most modulation changes follow real changes of the channel. The roadmap gave no SNR range | Acceptance criteria of DP4; decision of the project owner, reported to the supervisor with weekly report 2 |
| 2026-12-26 | Link adaptation | DP4 passed; thresholds, margin 3 dB, hysteresis 1 dB and the effective SNR as quality measure frozen | Decision point DP4, Algorithm Lock | Phase 4 starts from these fixed values |
| 2027-01-01 | Validation | Limits for the independent NumPy simulation (AC-9). z is the difference divided by its standard deviation. AWGN, 41 points: at most 6 points outside the 95 % interval, all \|z\| <= 4, chi-square <= 74.7. Fading: all \|z\| <= 3.5 | The old text asked for every point to be inside the 95 % interval. With 41 points, a correct program reaches this in only 12 % of the cases | Acceptance criterion AC-9; decision of the project owner |
| 2027-01-01 | Validation | AWGN points are simulated again in C++ with a fixed number of frames and new seeds. For fading, the result files of DP3 and DP4 are used | The AWGN runs of Phase 2 stop after 300 packet errors, so the number of frames depends on the result; fixed numbers make the comparison simpler | Six new files in `configs/phase4/` |
| 2027-01-01 | Results | The final CSV files are stored in `data/campaign/` with check sums. Logs, PDF files and run files are not stored | The results can be checked without repeating all simulations | About 0.1 MB in the repository |
| 2027-01-01 | Demo configuration | EXP channel with 2 taps and a decay of 0.5 samples instead of 5 and 1.5; margin 3 dB instead of 2 dB | The interpolation error of the long channel limited the demo to a PER above 50 % | Only configs/demo.json; no result of Phases 2 and 3 uses this file |
| 2027-01-01 | Specification | Rev. 1.4: special cases of the equaliser; state and feedback delay of the adaptive modulation; ZF and perfect CSI in build step B11; margin 3 dB; test ranges of AC-8; limits of AC-9; demo configuration | The document now agrees with the program and with the decisions in this table | Documentation only; no interface or equation of the program changed |
| 2027-01-01 | Speed | Speed is measured with callgrind (instructions) and with the program `bench_stages` and the run files of `ofdm_sim` (time). Google Benchmark is not used | One library less; the complete simulation must be measured anyway | Tools for AC-11; program code unchanged |
| 2027-01-01 | Speed | Optimisation planned for activity 4.4: (A) each value of erfc is calculated only once; (B) an effective SNR is calculated only when the decision rule needs it | The choice of the modulation takes 76.5 % of the time in case P1 and 77.1 % in case P2, mostly for erfc. If it becomes 2 times faster, the complete program becomes 1.62 times faster in P1. All other parts are below 20 % | No result may change: all files must stay byte-identical |
