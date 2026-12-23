"""Reference data for activity 2.4 (OFDM receiver and loop-back).

Usage, from the folder python/:
    python3 -m ofdmlab.phase2.golden_2_4 --json ../tests/golden/ofdm_rx.json    write inputs and expected values
    python3 -m ofdmlab.phase2.golden_2_4 --check ../tests/golden/ofdm_rx.json   compare a golden file with this code
    python3 -m ofdmlab.phase2.golden_2_4 --text python.txt                      write the comparison format

Only the Python standard library is needed.
"""
import argparse
import json
import math

from ..bit_source import build_frame, count_errors
from .golden_2_1 import COUNT_KEYS
from .golden_2_3 import DEFAULT, DEMO, FIELDS, SPECIAL, energy, pairs, same
from ..ofdm_rx import demodulate, extract_data, forward_dft
from ..ofdm_tx import Layout, build_grid, inverse_dft, modulate
from ..qam import BITS_PER_SYMBOL, ENERGY, decide, modulate as qam_modulate
from ..rng import Mt19937_64, random_bits


def require(ok, what):
    if not ok:
        raise SystemExit(f"Python self-check failed: {what}")


def self_check():
    row = [complex(i % 7 - 3, i % 4 - 1.5) for i in range(32)]
    back = forward_dft(inverse_dft(row))
    require(max(abs(a - b) for a, b in zip(row, back)) < 1e-12, "forward DFT after inverse DFT")
    require(abs(energy(forward_dft(row)) - energy(row)) < 1e-10, "energy is preserved")
    tone = forward_dft([1j ** (n % 4) for n in range(16)])      # exp(j 2 pi 4 n / 16)
    require(abs(tone[4] - 4) < 1e-12 and abs(tone[12]) < 1e-12, "sign of the exponent")


def disturbance(n, strength):
    """A fixed pattern instead of noise, so that both programs can add exactly the same values."""
    return complex(strength * (n * n % 101 - 50) / 50, strength * (n * n * n % 103 - 51) / 50)


def clear_of_borders(order, symbols):
    """No received value lies so close to a decision border that rounding could decide."""
    scale = math.sqrt(ENERGY[order])
    top = math.isqrt(order) - 2
    for s in symbols:
        for v in (s.real * scale, s.imag * scale):
            border = max(-top, min(top, 2 * round(v / 2)))
            if abs(v - border) < 1e-9:
                return False
    return True


def build():
    gen = Mt19937_64.from_seed_seq([2026, 4, 0, 0])
    layout = Layout(64, 52, 16, 2, 4)
    received = [complex(*((gen.next() % 2 ** 21) / 2 ** 20 - 1 for _ in range(2))) for _ in range(160)]
    raw = [({"name": "random_signal", **dict(zip(FIELDS, (64, 52, 16, 2, 4)))}, received,
            demodulate(layout, received))]

    frames = []
    for name, shape, order, seed, stream, payload, strength in (
            ("ideal_default_qpsk", DEFAULT, 4, 20261215, 0, 1024, 0.0),
            ("ideal_no_prefix", SPECIAL, 4, 11, 4, 64, 0.0),
            ("disturbed_demo_qpsk", DEMO, 4, 7, 0, 1024, 0.6),
            ("disturbed_demo_16qam", DEMO, 16, 7, 1, 1024, 0.25),
            ("disturbed_default_64qam", DEFAULT, 64, 20261215, 2, 1024, 0.06)):
        layout = Layout(*shape)
        frame_bits = layout.data_per_frame * BITS_PER_SYMBOL[order]
        sent = build_frame(random_bits(seed, stream, frame_bits), payload)
        signal = modulate(build_grid(layout, qam_modulate(order, sent)), layout.n_cp)
        signal = [v + disturbance(n, strength) for n, v in enumerate(signal)]
        rows = demodulate(layout, signal)
        data = extract_data(layout, rows)
        require(clear_of_borders(order, data), f"{name}: values close to a decision border")
        decided = [int(b) for s in data for b in decide(order, s)]
        info = {"name": name, **dict(zip(FIELDS, shape)), "modulation": order, "seed": seed, "stream": stream,
                "payload_bits": payload, "frame_bits": frame_bits, "strength": strength}
        frames.append((info, rows, data, decided, count_errors(sent, decided, payload)))
    return raw, frames


def to_json(raw, frames):
    return {"activity": "2.4",
            "raw": [{**info, "received": pairs(x), "grid": pairs(v for row in rows for v in row)}
                    for info, x, rows in raw],
            "frames": [{**info, "decided": "".join(map(str, bits)), **counts}
                       for info, _, _, bits, counts in frames]}


def to_text(raw, frames):
    lines = []
    for info, _, rows in raw:
        flat = [v for row in rows for v in row]
        lines += [f"raw {info['name']} {i} {v.real!r} {v.imag!r}" for i, v in enumerate(flat)]
    for info, rows, data, bits, counts in frames:
        name = info["name"]
        flat = [v for row in rows for v in row]
        lines += [f"grid {name} {i} {v.real!r} {v.imag!r}" for i, v in enumerate(flat)]
        lines += [f"data {name} {i} {v.real!r} {v.imag!r}" for i, v in enumerate(data)]
        text = "".join(map(str, bits))
        lines += [f"bits {name} {i} {text[i:i + 64]}" for i in range(0, len(text), 64)]
        lines.append(f"count {name}" + "".join(f" {k}={counts[k]}" for k in COUNT_KEYS))
    return "\n".join(lines) + "\n"


def main():
    parser = argparse.ArgumentParser(description="Reference data for activity 2.4")
    parser.add_argument("--json", help="write the golden file")
    parser.add_argument("--check", help="compare an existing golden file with this code")
    parser.add_argument("--text", help="write the expected values in the comparison format")
    args = parser.parse_args()
    self_check()
    raw, frames = build()
    data = to_json(raw, frames)
    if args.json:
        with open(args.json, "w", encoding="ascii", newline="\n") as f:
            f.write(json.dumps(data).replace("], [", "],\n[").replace("}, {", "},\n{") + "\n")
    if args.check:
        with open(args.check, encoding="ascii") as f:
            require(same(json.load(f), data), f"{args.check} agrees with the Python code")
    if args.text:
        with open(args.text, "w", encoding="ascii", newline="\n") as f:
            f.write(to_text(raw, frames))
    print("Python self-check passed: forward and inverse DFT, energy, sign of the exponent")


if __name__ == "__main__":
    main()
