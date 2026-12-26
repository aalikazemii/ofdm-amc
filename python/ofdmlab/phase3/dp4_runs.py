"""Simulations for decision point DP4 (activity 3.6). Every run is configs/default.json with the changes listed here.

Usage: python3 -m ofdmlab.phase3.dp4_runs DEFAULT_CONFIG OUTPUT_FOLDER     writes one configuration file per run
"""
import copy
import json
import os
import sys

FIXED = {"qpsk": 4, "16qam": 16, "64qam": 64}
SEEDS = range(1, 9)
GATE = [25.0, 36.0, 2.75]       # 25 / 27.75 / 30.5 / 33.25 / 36 dB
FULL = [0.0, 36.0, 3.0]
UPPER = [15.0, 36.0, 3.0]
HYSTERESIS = [20.0, 30.0, 5.0]
STUDY = [15.0, 30.0, 5.0]


def runs():
    """name -> (seed, SNR range, frames, {section: {key: value}})"""
    table = {}
    fixed = lambda m: {"link_adaptation": {"policy": "fixed", "fixed_modulation": m}}
    link = lambda **keys: {"link_adaptation": keys}
    for s in SEEDS:                                             # gate points: 8 independent simulations
        table[f"gate_adaptive_s{s}"] = (20270300 + s, GATE, 10000, {})
        table[f"gate_genie_s{s}"] = (20270310 + s, GATE, 10000, link(feedback_delay_frames=0))
        for i, (name, m) in enumerate(FIXED.items(), 2):
            table[f"gate_{name}_s{s}"] = (20270300 + 10 * i + s, GATE, 10000, fixed(m))
    table["curve_adaptive"] = (20270401, FULL, 40000, {})
    for i, (name, m) in enumerate(FIXED.items(), 2):
        table[f"curve_{name}"] = (20270400 + i, FULL, 40000, fixed(m))
    table["curve_genie"] = (20270405, UPPER, 40000, link(feedback_delay_frames=0))
    table["curve_delay2"] = (20270406, UPPER, 40000, link(feedback_delay_frames=2))
    table["curve_perfect"] = (20270407, UPPER, 40000,
                              {"receiver": {"estimator": "perfect", "noise_variance": "genie"}})
    for doppler in (10, 70):
        for h in (0, 1):
            table[f"hysteresis{h}_{doppler}hz"] = (20270410 + doppler, HYSTERESIS, 40000,
                                                   {"channel": {"doppler_hz": float(doppler)}, **link(hysteresis_db=float(h))})
    for spacing in (8, 4):
        eva = {"channel": {"pdp": "EVA"}, "ofdm": {"pilot_spacing": spacing}}
        table[f"eva{spacing}_adaptive"] = (20270500 + 10 * spacing, UPPER, 20000, eva)
        for i, (name, m) in enumerate(FIXED.items(), 1):
            table[f"eva{spacing}_{name}"] = (20270500 + 10 * spacing + i, UPPER, 20000, {**eva, **fixed(m)})
    table["study_epa"] = (20270601, STUDY, 40000, {})
    table["study_eva4"] = (20270602, STUDY, 20000, {"channel": {"pdp": "EVA"}, "ofdm": {"pilot_spacing": 4}})
    return table


def config_of(default, name, folder):
    seed, sweep, frames, changes = runs()[name]
    config = copy.deepcopy(default)
    config.update(profile=name, seed=seed)
    for section, values in changes.items():
        for key, value in values.items():
            if key not in config[section]:
                raise SystemExit(f"{name}: unknown key {section}.{key}")
            config[section][key] = value
    config["sweep"] = {"snr_db": sweep, "min_packet_errors": 1, "min_frames": frames, "max_frames": frames}
    config["output"] = {"dir": folder}
    return config


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    with open(sys.argv[1], encoding="utf-8") as f:
        default = json.load(f)
    folder = os.path.join(sys.argv[2], "configs")
    os.makedirs(folder, exist_ok=True)
    for name in runs():
        with open(os.path.join(folder, name + ".json"), "w", encoding="utf-8", newline="\n") as f:
            f.write(json.dumps(config_of(default, name, sys.argv[2]), indent=2) + "\n")
        print(name)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
