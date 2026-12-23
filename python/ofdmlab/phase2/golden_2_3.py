"""Reference data for activity 2.3 (OFDM transmitter).

Usage, from the folder python/:
    python3 -m ofdmlab.phase2.golden_2_3 --json ../tests/golden/ofdm_tx.json    write inputs and expected values
    python3 -m ofdmlab.phase2.golden_2_3 --check ../tests/golden/ofdm_tx.json   compare a golden file with this code
    python3 -m ofdmlab.phase2.golden_2_3 --text python.txt                      write the comparison format

Only the Python standard library is needed.
"""
import argparse
import json
import math

from ..bit_source import build_frame
from ..ofdm_tx import Layout, build_grid, inverse_dft, modulate, pilots
from ..qam import BITS_PER_SYMBOL, modulate as qam_modulate
from ..rng import random_bits

FIELDS = ("n_fft", "n_active", "n_cp", "n_symbols", "pilot_spacing")
DEFAULT = (256, 200, 18, 14, 8)
DEMO = (64, 52, 16, 14, 4)
SPECIAL = (128, 100, 0, 2, 6)       # no cyclic prefix; K is not a multiple of the pilot spacing


def require(ok, what):
    if not ok:
        raise SystemExit(f"Python self-check failed: {what}")


def energy(values):
    return math.fsum(v.real ** 2 + v.imag ** 2 for v in values)


def self_check():
    signs = [(round(p.real * math.sqrt(2)), round(p.imag * math.sqrt(2))) for p in pilots(8)]
    require(signs == [(1, 1), (1, 1), (-1, -1), (-1, -1), (1, -1), (-1, -1), (1, 1), (1, 1)],
            "first eight pilots of the specification")
    layout = Layout(*DEFAULT)
    require((len(layout.pilot_bins), len(layout.data_bins)) == (25, 175), "25 pilots and 175 data bins")
    require([layout.bins[a] for a in (0, 98, 99, 100, 101, 199)] == [156, 254, 255, 1, 2, 100],
            "bins of the specification")
    row = [0j] * 16
    row[3] = 1 + 0j
    x = inverse_dft(row)
    require(abs(x[0] - 0.25) < 1e-15 and abs(x[4] - (-0.25j)) < 1e-15, "single tone")
    row = [complex(i % 5 - 2, i % 3 - 1) for i in range(32)]
    require(abs(energy(inverse_dft(row)) - energy(row)) < 1e-10, "energy is preserved")


def build():
    frames = []
    for name, shape, order, seed, stream, payload, keep in (
            ("demo_qpsk", DEMO, 4, 7, 0, 1024, True),
            ("demo_16qam", DEMO, 16, 7, 1, 1024, False),
            ("no_prefix_qpsk", SPECIAL, 4, 11, 4, 64, True),
            ("default_64qam", DEFAULT, 64, 20261215, 2, 1024, False)):
        layout = Layout(*shape)
        frame_bits = layout.data_per_frame * BITS_PER_SYMBOL[order]
        bits = build_frame(random_bits(seed, stream, frame_bits), payload)
        rows = build_grid(layout, qam_modulate(order, bits))
        frames.append(({"name": name, **dict(zip(FIELDS, shape)), "modulation": order, "seed": seed,
                        "stream": stream, "payload_bits": payload, "frame_bits": frame_bits},
                       rows, modulate(rows, layout.n_cp), keep))
    tones = []
    for k in (0, 1, 13, 32, 63):
        row = [0j] * 64
        row[k] = 1 + 0j
        tones.append(({"bin": k, **dict(zip(FIELDS, (64, 52, 16, 1, 4)))}, modulate([row], 16)))
    return frames, tones


def pairs(values):
    return [[v.real, v.imag] for v in values]


def to_json(frames, tones):
    out = {"activity": "2.3", "frames": [], "tones": []}
    for info, rows, signal, keep in frames:
        entry = dict(info)
        if keep:
            entry["grid"] = pairs(v for row in rows for v in row)
            entry["time"] = pairs(signal)
        out["frames"].append(entry)
    out["tones"] = [{**info, "time": pairs(signal)} for info, signal in tones]
    return out


def to_text(frames, tones):
    lines = []
    for info, rows, signal, _ in frames:
        name, n_fft, n_cp = info["name"], info["n_fft"], info["n_cp"]
        flat = [v for row in rows for v in row]
        lines += [f"grid {name} {i} {v.real!r} {v.imag!r}" for i, v in enumerate(flat)]
        lines += [f"time {name} {i} {v.real!r} {v.imag!r}" for i, v in enumerate(signal)]
        for m, row in enumerate(rows):
            start = m * (n_fft + n_cp) + n_cp
            lines.append(f"energy {name} {m} {energy(row)!r} {energy(signal[start:start + n_fft])!r}")
    for info, signal in tones:
        lines += [f"tone {info['bin']} {i} {v.real!r} {v.imag!r}" for i, v in enumerate(signal)]
    return "\n".join(lines) + "\n"


def same(a, b):
    """Equal structure and inputs; decimal numbers may differ in the last digits between computers."""
    if isinstance(a, float) and isinstance(b, float):
        return abs(a - b) < 1e-12
    if type(a) is not type(b):
        return False
    if isinstance(a, dict):
        return a.keys() == b.keys() and all(same(a[k], b[k]) for k in a)
    if isinstance(a, list):
        return len(a) == len(b) and all(map(same, a, b))
    return a == b


def main():
    parser = argparse.ArgumentParser(description="Reference data for activity 2.3")
    parser.add_argument("--json", help="write the golden file")
    parser.add_argument("--check", help="compare an existing golden file with this code")
    parser.add_argument("--text", help="write the expected values in the comparison format")
    args = parser.parse_args()
    self_check()
    frames, tones = build()
    data = to_json(frames, tones)
    if args.json:
        with open(args.json, "w", encoding="ascii", newline="\n") as f:
            f.write(json.dumps(data).replace("], [", "],\n[").replace("}, {", "},\n{") + "\n")
    if args.check:
        with open(args.check, encoding="ascii") as f:
            require(same(json.load(f), data), f"{args.check} agrees with the Python code")
    if args.text:
        with open(args.text, "w", encoding="ascii", newline="\n") as f:
            f.write(to_text(frames, tones))
    print("Python self-check passed: pilots, bins, single tone, energy")


if __name__ == "__main__":
    main()
