# Speed measurements

| File | Contents |
|---|---|
| `before.csv`, `before_environment.json` | speed before the optimisation, and the computer and compiler used |

```sh
scripts/phase4/profile.sh before            # repeat the measurement; no other program may run
```

Times depend on the computer. Compare only values from the same computer.

## Cases

| Case | Configuration | Frames |
|---|---|---|
| P1 | `profile_adaptive_epa`: adaptive modulation, EPA, 30 dB | 3000 |
| P2 | `profile_adaptive_eva`: adaptive modulation, EVA, 15 to 36 dB, 8 points | 2400 |
| P3 | `profile_fixed_epa`: 64-QAM, EPA, 30 dB | 9000 |
| P4 | `profile_awgn`: 64-QAM, AWGN, 24 dB, perfect channel knowledge | 9000 |

## Columns

| Column | Meaning |
|---|---|
| `case` | name of the configuration in `configs/phase4/` |
| `measurement` | `bench`: program `bench_stages`, time of each part; `program`: complete program `ofdm_sim`; `callgrind`: number of executed instructions |
| `part` | part of the program; `whole` is the complete simulation |
| `repetition` | 1 to 10 for times, 1 for instructions |
| `frames` | simulated frames |
| `value`, `unit` | seconds or instructions for all these frames, including called functions |
