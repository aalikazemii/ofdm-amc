"""Reference data for activity 2.6 (fading channel).

Usage, from the folder python/:
    python3 -m ofdmlab.phase2.golden_2_6 --json ../tests/golden/channel.json    write inputs and expected values
    python3 -m ofdmlab.phase2.golden_2_6 --check ../tests/golden/channel.json   compare a golden file with this code
    python3 -m ofdmlab.phase2.golden_2_6 --text python.txt                      write the comparison format
    python3 -m ofdmlab.phase2.golden_2_6 --stats cpp_stats.txt                  compare C++ statistics with theory

Only the Python standard library is needed.
"""
import argparse
import json
import math

from ..awgn import NoisyStream
from ..bit_source import build_frame, count_errors
from .golden_2_1 import COUNT_KEYS
from .golden_2_3 import DEFAULT, DEMO, FIELDS, pairs, same
from ..ofdm_rx import demodulate
from ..ofdm_tx import Layout, build_grid, modulate
from ..qam import BITS_PER_SYMBOL, decide, modulate as qam_modulate
from ..tdl import FadingChannel, bessel_j0, correlation, profile_3gpp, profile_exponential

FS_DEFAULT = 3.84e6
T_DEFAULT = 14 * 274 / FS_DEFAULT
FRAMES = 5


def require(ok, what):
    if not ok:
        raise SystemExit(f"Python self-check failed: {what}")


def profiles():
    return {"EPA": profile_3gpp("EPA", FS_DEFAULT), "EVA": profile_3gpp("EVA", FS_DEFAULT),
            "ETU": profile_3gpp("ETU", FS_DEFAULT), "EXP": profile_exponential(5, 1.5)}


def self_check():
    require(abs(bessel_j0(1.0) - 0.7651976865579666) < 1e-14, "J0(1)")
    require(abs(bessel_j0(2.404825557695773)) < 1e-14, "first zero of J0")
    for name, profile in profiles().items():
        require(abs(sum(p for _, p in profile) - 1) < 1e-12, f"total power of {name}")
    # Example by hand: gains 1 and 0.5j with delays 0 and 1.
    channel = FadingChannel([(0, 0.8), (1, 0.2)], 1.0)
    channel.gains = [1 + 0j, 0.5j]
    require(channel.apply([1, 2, 3]) == [1, 2 + 0.5j, 3 + 1j], "sum of delayed copies")
    expected = (1 + 0.5j, 1.5, 1 - 0.5j, 0.5)
    require(max(abs(a - b) for a, b in zip(channel.response(4), expected)) < 1e-15, "frequency response")


def build():
    table = profiles()
    out = {"activity": "2.6"}
    out["profiles"] = [{"name": n, "delays": [d for d, _ in p], "powers": [q for _, q in p]} for n, p in table.items()]
    out["correlations"] = [{"doppler_hz": f, "frame_time_s": T_DEFAULT, "rho": correlation(f, T_DEFAULT)}
                           for f in (0.0, 5.0, 70.0, 300.0)]
    out["cases"] = []
    details = []
    for name, profile, rho, shape, order, seed, stream in (
            ("epa_70Hz_qpsk", "EPA", correlation(70.0, T_DEFAULT), DEFAULT, 4, 20261215, 0),
            ("eva_300Hz_64qam", "EVA", correlation(300.0, T_DEFAULT), DEFAULT, 64, 20261215, 1),
            ("exp_demo_16qam", "EXP", 0.9, DEMO, 16, 7, 2)):
        layout = Layout(*shape)
        frame_bits = layout.data_per_frame * BITS_PER_SYMBOL[order]
        gen = NoisyStream(seed, stream)
        channel = FadingChannel(table[profile], rho)
        paths = []
        for _ in range(FRAMES):
            channel.next_frame(gen)
            paths.append(list(channel.gains))
            sent = build_frame(gen.bits(frame_bits), 1024)
        # Only the last frame is sent through the whole chain; this keeps the reference fast.
        rows = build_grid(layout, qam_modulate(order, sent))
        output = channel.apply(modulate(rows, layout.n_cp))
        response = channel.response(layout.n_fft)
        grid = demodulate(layout, output)
        worst = max(abs(y - h * x) for ry, rx in zip(grid, rows) for y, h, x in zip(ry, response, rx))
        require(worst < 1e-12, f"{name}: Y = H X on every bin")
        decided = [int(b) for row in grid for k in layout.data_bins for b in decide(order, row[k] / response[k])]
        counts = count_errors(sent, decided, 1024)
        out["cases"].append({"name": name, "profile": profile, "rho": rho, **dict(zip(FIELDS, shape)),
                             "modulation": order, "seed": seed, "stream": stream, "payload_bits": 1024,
                             "frame_bits": frame_bits, "frame_count": FRAMES,
                             "gains": [pairs(p) for p in paths], "response": pairs(response), "counts": counts})
        details.append(output)
    return out, details


def to_text(data, details):
    lines = []
    for p in data["profiles"]:
        lines += [f"profile {p['name']} {d} {q!r}" for d, q in zip(p["delays"], p["powers"])]
    lines += [f"rho {i} {c['rho']!r}" for i, c in enumerate(data["correlations"])]
    delays = {p["name"]: p["delays"] for p in data["profiles"]}
    for case, output in zip(data["cases"], details):
        name = case["name"]
        for f, gains in enumerate(case["gains"]):
            lines += [f"gain {name} {f} {d} {re!r} {im!r}" for d, (re, im) in zip(delays[case["profile"]], gains)]
        lines += [f"response {name} {k} {re!r} {im!r}" for k, (re, im) in enumerate(case["response"])]
        lines += [f"output {name} {i} {v.real!r} {v.imag!r}" for i, v in enumerate(output)]
        lines.append(f"count {name}" + "".join(f" {k}={case['counts'][k]}" for k in COUNT_KEYS))
    return "\n".join(lines) + "\n"


def stats_table():
    """Name in the C++ output, title, theory, lowest and highest allowed value."""
    rows = []
    for name in ("EPA", "EVA"):
        rows += [(f"{name}_gain_low", f"{name}: E|H|^2, lowest bin", 1.0, 0.98, 1.02),
                 (f"{name}_gain_high", f"{name}: E|H|^2, highest bin", 1.0, 0.98, 1.02)]
    for name in ("EPA", "EVA"):
        rows += [(f"{name}_power_{d}", f"{name}: power of path {d}", p, 0.95 * p, 1.05 * p) for d, p in profiles()[name]]
    for f in (5, 70, 300):
        rho = correlation(float(f), T_DEFAULT)
        rows.append((f"rho_{f}Hz", f"Correlation at {f} Hz", rho, rho - 0.02, rho + 0.02))
    rho = correlation(70.0, T_DEFAULT)
    rows.append(("rho2_70Hz", "Correlation, 2 frames, 70 Hz", rho ** 2, rho ** 2 - 0.02, rho ** 2 + 0.02))
    rows += [("ber_cp18", "EVA without noise, prefix 18", 0.0, 0.0, 0.0),
             ("ber_cp10", "EVA without noise, prefix 10", 0.0, 0.0, 0.0),
             ("ber_cp4", "EVA without noise, prefix 4", None, 1e-3, 1e-2)]
    return rows


def compare_stats(path):
    values = {}
    with open(path, encoding="ascii") as f:
        for line in f:
            parts = line.split()
            if len(parts) != 3 or parts[0] != "stat":
                print(f"Unexpected line in the C++ output: {line.rstrip()!r}")
                return 1
            values[parts[1]] = float(parts[2])
    print(f"\n{'Quantity':<32}{'Theory':>11}{'C++':>11}{'Allowed range':>24}   Result")
    table = stats_table()
    ok = set(values) == {row[0] for row in table}
    for key, title, theory, low, high in table:
        shown = "errors" if theory is None else f"{theory:.5f}"
        if key not in values:
            print(f"{title:<32}{shown:>11}   value missing in the C++ output")
            continue
        good = low <= values[key] <= high
        ok = ok and good
        limits = f"{low:.5f} .. {high:.5f}"
        print(f"{title:<32}{shown:>11}{values[key]:>11.5f}{limits:>24}   {'OK' if good else 'OUTSIDE'}")
    print(f"\n{'STATISTICS AGREE WITH THEORY' if ok else 'STATISTICS DO NOT AGREE WITH THEORY'}")
    return 0 if ok else 1


def main():
    parser = argparse.ArgumentParser(description="Reference data for activity 2.6")
    parser.add_argument("--json", help="write the golden file")
    parser.add_argument("--check", help="compare an existing golden file with this code")
    parser.add_argument("--text", help="write the expected values in the comparison format")
    parser.add_argument("--stats", help="compare the statistics of dump_2_6 with theory")
    args = parser.parse_args()
    if args.stats:
        return compare_stats(args.stats)
    self_check()
    data, details = build()
    if args.json:
        with open(args.json, "w", encoding="ascii", newline="\n") as f:
            f.write(json.dumps(data).replace("], [", "],\n[").replace("}, {", "},\n{") + "\n")
    if args.check:
        with open(args.check, encoding="ascii") as f:
            require(same(json.load(f), data), f"{args.check} agrees with the Python code")
    if args.text:
        with open(args.text, "w", encoding="ascii", newline="\n") as f:
            f.write(to_text(data, details))
    print("Python self-check passed: J0, profile powers, example by hand, Y = H X")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
