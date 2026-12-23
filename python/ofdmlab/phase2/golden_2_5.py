"""Reference data for activity 2.5 (AWGN channel, SNR convention, overhead).

Usage, from the folder python/:
    python3 -m ofdmlab.phase2.golden_2_5 --json ../tests/golden/awgn.json    write inputs and expected values
    python3 -m ofdmlab.phase2.golden_2_5 --check ../tests/golden/awgn.json   compare a golden file with this code
    python3 -m ofdmlab.phase2.golden_2_5 --text python.txt                   write the comparison format
    python3 -m ofdmlab.phase2.golden_2_5 --ber cpp_ber.txt                   compare simulated BER with theory

Only the Python standard library is needed.
"""
import argparse
import json
import math

from ..awgn import (NoisyStream, equivalent_snr, noise_variance, overhead, simulate_ber, theory_ber,
                    theory_ber_by_levels)
from ..bit_source import build_frame, count_errors
from .golden_2_1 import COUNT_KEYS
from .golden_2_3 import DEFAULT, DEMO, FIELDS, pairs, same
from ..ofdm_rx import demodulate, extract_data
from ..ofdm_tx import Layout, build_grid, modulate
from ..qam import BITS_PER_SYMBOL, decide, modulate as qam_modulate

NAMES = {4: "QPSK", 16: "16-QAM", 64: "64-QAM"}
LIMIT_DB = 0.2
BER_POINTS = ((4, 4.0), (4, 8.0), (4, 10.0), (16, 10.0), (16, 15.0), (16, 17.0), (64, 16.0), (64, 21.0), (64, 23.0))


def require(ok, what):
    if not ok:
        raise SystemExit(f"Python self-check failed: {what}")


def self_check():
    for order, snr in BER_POINTS:
        a, b = theory_ber(order, snr), theory_ber_by_levels(order, snr)
        require(abs(a - b) < 1e-9 * a, f"two formulas for the BER of {NAMES[order]}")
    require(abs(theory_ber(4, 8.0) - 0.5 * math.erfc(math.sqrt(10 ** 0.8 / 2))) < 1e-15, "BER of QPSK")
    stream = NoisyStream(1, 1)
    noise = stream.add_noise([0j] * 20000, 0.5)
    require(abs(sum(abs(v) ** 2 for v in noise) / 20000 / 0.5 - 1) < 0.03, "noise variance")


def build():
    out = {"activity": "2.5"}
    out["variances"] = [{"snr_db": s, "variance": noise_variance(s)} for s in (-3.0, 0.0, 8.0, 10.0, 15.0, 21.0, 30.0)]
    out["noise"] = []
    for name, seed, stream, variance, skip in (("start_of_stream", 20261215, 0, 1.0, 0),
                                               ("after_bits", 7, 3, 0.1, 1092)):
        gen = NoisyStream(seed, stream)
        gen.bits(skip)
        out["noise"].append({"name": name, "seed": seed, "stream": stream, "skip_bits": skip, "variance": variance,
                             "count": 101, "samples": pairs(gen.add_noise([0j] * 101, variance))})
    out["overhead"] = []
    for name, shape in (("default", DEFAULT), ("demo", DEMO)):
        layout = Layout(*shape)
        entry = {"name": name, **dict(zip(FIELDS, shape)), "spacing_hz": 15000.0, "payload_bits": 1024,
                 "results": []}
        for order, k in BITS_PER_SYMBOL.items():
            eta, goodput, se = overhead(shape[0], shape[1], shape[2], shape[3], len(layout.data_bins), 15000.0, 1024, k)
            entry["efficiency"] = eta
            entry["results"].append({"modulation": order, "goodput_bps": goodput, "spectral_efficiency": se})
        out["overhead"].append(entry)

    received = []
    out["frames"] = []
    for name, shape, order, seed, stream, snr in (("demo_qpsk_4dB", DEMO, 4, 7, 0, 4.0),
                                                  ("default_qpsk_8dB", DEFAULT, 4, 20261215, 0, 8.0),
                                                  ("default_16qam_17dB", DEFAULT, 16, 20261215, 1, 17.0),
                                                  ("default_64qam_24dB", DEFAULT, 64, 20261215, 2, 24.0)):
        layout = Layout(*shape)
        frame_bits = layout.data_per_frame * BITS_PER_SYMBOL[order]
        gen = NoisyStream(seed, stream)
        counts = []
        for _ in range(3):
            sent = build_frame(gen.bits(frame_bits), 1024)
            signal = modulate(build_grid(layout, qam_modulate(order, sent)), layout.n_cp)
            data = extract_data(layout, demodulate(layout, gen.add_noise(signal, noise_variance(snr))))
            decided = [int(b) for s in data for b in decide(order, s)]
            counts.append(count_errors(sent, decided, 1024))
        received.append(data)
        out["frames"].append({"name": name, **dict(zip(FIELDS, shape)), "modulation": order, "seed": seed,
                              "stream": stream, "payload_bits": 1024, "frame_bits": frame_bits, "snr_db": snr,
                              "frame_count": 3, "counts": counts})
    out["ber_points"] = [{"modulation": m, "snr_db": s, "frame_count": 200, "seed": 20261215, "stream": 100 + i}
                         for i, (m, s) in enumerate(BER_POINTS)]
    return out, received


def to_text(data, received):
    lines = [f"variance {i} {v['variance']!r}" for i, v in enumerate(data["variances"])]
    for n in data["noise"]:
        lines += [f"noise {n['name']} {i} {re!r} {im!r}" for i, (re, im) in enumerate(n["samples"])]
    for c in data["overhead"]:
        lines.append(f"efficiency {c['name']} {c['efficiency']!r}")
        lines += [f"goodput {c['name']} {r['modulation']} {r['goodput_bps']!r}" for r in c["results"]]
        lines += [f"spectral {c['name']} {r['modulation']} {r['spectral_efficiency']!r}" for r in c["results"]]
    for f, values in zip(data["frames"], received):
        lines += [f"received {f['name']} {i} {v.real!r} {v.imag!r}" for i, v in enumerate(values)]
        lines += [f"count {f['name']} {i}" + "".join(f" {k}={c[k]}" for k in COUNT_KEYS)
                  for i, c in enumerate(f["counts"])]
    return "\n".join(lines) + "\n"


def compare_ber(path):
    """Table: theory, a small Python simulation, and the full C++ chain."""
    with open(path, encoding="ascii") as f:
        rows = [line.split() for line in f]
    print(f"\n{'Modulation':<12}{'SNR (dB)':>9}{'Theory':>12}{'Python':>12}{'C++':>12}{'C++ shift (dB)':>16}   Result")
    ok = len(rows) == len(BER_POINTS)
    for i, (order, snr) in enumerate(BER_POINTS):
        good_line = i < len(rows) and len(rows[i]) == 5 and rows[i][0] == "ber" \
            and int(rows[i][1]) == order and float(rows[i][2]) == snr
        if not good_line:
            print(f"{NAMES[order]:<12}{snr:>9.1f}   line missing or wrong in the C++ output")
            ok = False
            continue
        bits, errors = int(rows[i][3]), int(rows[i][4])
        n, e = simulate_ber(order, snr, 200000, 1000 + i)
        ber = errors / bits if bits else 0.0
        shift = snr - equivalent_snr(order, ber) if errors else math.inf
        good = abs(shift) <= LIMIT_DB
        ok = ok and good
        print(f"{NAMES[order]:<12}{snr:>9.1f}{theory_ber(order, snr):>12.3e}{e / n:>12.3e}{ber:>12.3e}{shift:>+16.3f}"
              f"   {'OK' if good else 'OUTSIDE'}")
    print(f"\n{'BER AGREES WITH THEORY' if ok else 'BER DOES NOT AGREE WITH THEORY'} (limit +-{LIMIT_DB} dB)")
    return 0 if ok else 1


def main():
    parser = argparse.ArgumentParser(description="Reference data for activity 2.5")
    parser.add_argument("--json", help="write the golden file")
    parser.add_argument("--check", help="compare an existing golden file with this code")
    parser.add_argument("--text", help="write the expected values in the comparison format")
    parser.add_argument("--ber", help="compare the BER output of dump_2_5 with theory")
    args = parser.parse_args()
    if args.ber:
        return compare_ber(args.ber)
    self_check()
    data, received = build()
    if args.json:
        with open(args.json, "w", encoding="ascii", newline="\n") as f:
            f.write(json.dumps(data).replace("], [", "],\n[").replace("}, {", "},\n{") + "\n")
    if args.check:
        with open(args.check, encoding="ascii") as f:
            require(same(json.load(f), data), f"{args.check} agrees with the Python code")
    if args.text:
        with open(args.text, "w", encoding="ascii", newline="\n") as f:
            f.write(to_text(data, received))
    print("Python self-check passed: theoretical BER in two ways, noise variance")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
