# Results of the simulations

One CSV file for each simulation, 93 files with more than 13 million frames. All figures and results in this project come from these files.

```sh
scripts/run_all.sh              # simulate everything and compare with the files in this folder
(cd data/campaign && sha256sum -c --quiet SHA256SUMS)   # check that the files were not changed
```

| Folder | Group | Contents |
|---|---|---|
| `dp2/` | C1 | AWGN, perfect CSI, 41 SNR points |
| `dp3/` | C2 | channel estimation and equalisers; `estimation_mse.csv`: error of the channel estimate |
| `calibration/` | C3 | choice of the margin (1, 2, 3 and 4 dB), own random numbers |
| `dp4/` | C4 | adaptive modulation against QPSK, 16-QAM and 64-QAM; hysteresis; feedback delay |
| `extra/` | C5, C6 | speed of the channel: 10 to 300 Hz; hysteresis: 0 to 3 dB |

The configuration files are `configs/awgn_*.json` and `configs/phase3/*.json`. The configurations of the groups C4 to C6 are created by `python/ofdmlab/phase3/dp4_runs.py` and `python/ofdmlab/phase4/campaign.py`.

## Columns

One line for each SNR value.

| Column | Meaning |
|---|---|
| `snr_db` | mean SNR per data subcarrier (Es/N0) in dB |
| `frames`, `bits`, `packets` | sent frames, bits (1040 in each packet: 1024 data bits and 16 CRC bits) and packets |
| `bit_errors`, `ber` | wrong bits and bit error rate |
| `packet_errors`, `per` | lost packets and packet error rate |
| `per_ci_low`, `per_ci_high` | 95 % interval of the PER for independent packets; in fading it is too narrow |
| `goodput_bps` | data bits of the correct packets per second |
| `spectral_efficiency` | goodput divided by the used bandwidth, in b/s/Hz |
| `frames_qpsk`, `frames_16qam`, `frames_64qam` | frames sent with each modulation |
| `modulation_changes` | changes of the modulation between frames |

`estimation_mse.csv` and the files `study_*_quality.csv` come from two small programs in `tests/tools/phase3/` and have their own columns.

## Are the results identical on another computer?

Identical with GCC 13.3 and glibc 2.39 (Ubuntu 24.04), also with another number of processes. Another compiler or mathematical library can change the last digits. `run_all.sh` then reports `REPRODUCED, EXCEPT ROUNDING`: all counters must be equal and the other numbers must agree to 1e-9.
