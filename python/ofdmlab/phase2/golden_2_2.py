"""Reference data for activity 2.2 (mapper and demapper).

Usage, from the folder python/:
    python3 -m ofdmlab.phase2.golden_2_2 --json ../tests/golden/qam.json    write inputs and expected values
    python3 -m ofdmlab.phase2.golden_2_2 --text python.txt                  write the values in the comparison format

Only the Python standard library is needed.
"""
import argparse
import json
import math

from ..bit_source import build_frame
from ..qam import BITS_PER_SYMBOL, ENERGY, constellation, decide, modulate
from ..rng import Mt19937_64, random_bits

NAMES = {4: "qpsk", 16: "16qam", 64: "64qam"}


def require(ok, what):
    if not ok:
        raise SystemExit(f"Python self-check failed: {what}")


def self_check():
    for order in NAMES:
        points = constellation(order)
        require(abs(average_energy(order) - 1) < 1e-12, f"average energy of {NAMES[order]}")
        require(len({p for _, p in points}) == order, f"{NAMES[order]}: all points are different")
        step = 2 / math.sqrt(ENERGY[order])
        for label, p in points:
            require(decide(order, p) == label, f"{NAMES[order]}: decision without noise")
            for other, q in points:
                if abs(abs(p - q) - step) < 1e-9:
                    require(sum(a != b for a, b in zip(label, other)) == 1, f"{NAMES[order]}: Gray code")


def average_energy(order):
    return math.fsum(p.real ** 2 + p.imag ** 2 for _, p in constellation(order)) / order


def noisy_symbols(order, count):
    """Constellation points moved by a uniform random amount of up to 1.6 levels on each axis.

    Only operations with an exactly defined result are used, so every computer writes the same file.
    Values very close to a decision border are skipped, because rounding could decide there.
    """
    gen = Mt19937_64.from_seed_seq([2026, 0, order, 0])
    top = math.isqrt(order) - 1
    scale = math.sqrt(ENERGY[order])

    def axis():
        while True:
            level = 2 * (gen.next() % (top + 1)) - top
            v = level + ((gen.next() % 2 ** 21) / 2 ** 20 - 1) * 1.6
            nearest_border = 2 * round(v / 2)
            if abs(v - nearest_border) > 1e-3:
                return v / scale

    return [(axis(), axis()) for _ in range(count)]


def build():
    points = [{"modulation": m, "average_energy": average_energy(m),
               "points": [{"bits": b, "re": p.real, "im": p.imag} for b, p in constellation(m)]}
              for m in NAMES]
    frames = []
    for m, stream in ((4, 0), (16, 1), (64, 2)):      # one frame of the demo configuration, 546 symbols
        n = 546 * BITS_PER_SYMBOL[m]
        bits = build_frame(random_bits(7, stream, n), 1024)
        frames.append({"name": f"demo_{NAMES[m]}", "modulation": m, "seed": 7, "stream": stream,
                       "payload_bits": 1024, "frame_bits": n,
                       "symbols": [[s.real, s.imag] for s in modulate(m, bits)]})
    far = [(5.0, -5.0), (-1e6, 0.1), (0.1, 1e300), (-1e300, -1e300)]
    decisions = []
    for m in NAMES:
        symbols = noisy_symbols(m, 200) + far
        decisions.append({"name": f"noisy_{NAMES[m]}", "modulation": m, "symbols": [list(s) for s in symbols],
                          "bits": [decide(m, complex(*s)) for s in symbols]})
    return {"activity": "2.2", "constellations": points, "frames": frames, "decisions": decisions}


def to_text(data):
    """One value per line. The C++ program dump_2_2 writes the same lines."""
    lines = []
    for c in data["constellations"]:
        lines += [f"point {c['modulation']} {p['bits']} {p['re']!r} {p['im']!r}" for p in c["points"]]
    lines += [f"energy {c['modulation']} {c['average_energy']!r}" for c in data["constellations"]]
    for f in data["frames"]:
        lines += [f"symbol {f['name']} {i} {re!r} {im!r}" for i, (re, im) in enumerate(f["symbols"])]
    for d in data["decisions"]:
        lines += [f"decision {d['name']} {i} {b}" for i, b in enumerate(d["bits"])]
    return "\n".join(lines) + "\n"


def main():
    parser = argparse.ArgumentParser(description="Reference data for activity 2.2")
    parser.add_argument("--json", help="golden file with inputs and expected values")
    parser.add_argument("--text", help="expected values in the comparison format")
    args = parser.parse_args()
    self_check()
    data = build()
    if args.json:
        text = json.dumps(data).replace("}, {", "},\n{").replace("], [", "],\n[").replace('": [{', '": [\n{')
        with open(args.json, "w", encoding="ascii", newline="\n") as f:
            f.write(text + "\n")
    if args.text:
        with open(args.text, "w", encoding="ascii", newline="\n") as f:
            f.write(to_text(data))
    print("Python self-check passed: unit energy, Gray code, decision without noise")


if __name__ == "__main__":
    main()
