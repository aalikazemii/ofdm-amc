"""Reference data for activity 2.1 (bit source, packets, CRC-16).

Usage, from the folder python/:
    python3 -m ofdmlab.phase2.golden_2_1 --json ../tests/golden/crc.json    write inputs and expected values
    python3 -m ofdmlab.phase2.golden_2_1 --text python.txt                  write the values in the comparison format

Only the Python standard library is needed.
"""
import argparse
import binascii
import json

from ..bit_source import build_frame, count_errors, crc16, packets_and_padding
from ..rng import Mt19937_64, random_bits

BASE_SEED = 20261215
COUNT_KEYS = ("bits", "bit_errors", "packets", "packet_errors", "crc_failures", "good_payload_bits")


def text_bits(text):
    return [(byte >> s) & 1 for byte in text.encode("ascii") for s in range(7, -1, -1)]


def pn9(count):
    u = [1] * 9
    while len(u) < count + 9:
        u.append(u[-4] ^ u[-9])
    return u[9:9 + count]


def join(bits):
    return "".join(map(str, bits))


def require(ok, what):
    if not ok:
        raise SystemExit(f"Python self-check failed: {what}")


def self_check():
    """Checks against sources outside this project."""
    require(crc16(text_bits("123456789")) == 0x29B1, "published check value of CRC-16/CCITT-FALSE")
    for n in (1, 2, 17, 128, 130):
        bits = random_bits(1, n, 8 * n)
        data = bytes(int(join(bits[8 * i:8 * i + 8]), 2) for i in range(n))
        require(crc16(bits) == binascii.crc_hqx(data, 0xFFFF), "CRC function of the standard library")
    gen = Mt19937_64.from_value(5489)
    for _ in range(9999):
        gen.next()
    require(gen.next() == 9981545732273789042, "value 10000 of std::mt19937_64 from the C++ standard")


def build():
    crc_inputs = [
        ("check_123456789", text_bits("123456789")),
        ("one_bit_0", [0]),
        ("one_bit_1", [1]),
        ("zeros_1024", [0] * 1024),
        ("ones_1024", [1] * 1024),
        ("pn9_1024", pn9(1024)),
        ("first_bit_only_1024", [1] + [0] * 1023),
        ("last_bit_only_1024", [0] * 1023 + [1]),
    ] + [(f"random_{n}", random_bits(99, n, n)) for n in (7, 16, 100, 1040)]
    crc = [{"name": n, "bits": join(b), "crc": f"{crc16(b):04X}"} for n, b in crc_inputs]

    packets = []
    for payload, frame_bits in ((1024, 4900), (1024, 9800), (1024, 14700), (1024, 1092), (1024, 2184),
                                (1024, 3276), (1024, 1040), (1024, 1039), (512, 4900)):
        p, pad = packets_and_padding(frame_bits, payload)
        packets.append({"payload_bits": payload, "frame_bits": frame_bits, "packets": p, "padding": pad})

    frames, sent = [], {}
    for name, seed, stream, payload, frame_bits in (
            ("default_qpsk", BASE_SEED, 0, 1024, 4900),
            ("default_16qam", BASE_SEED, 1, 1024, 9800),
            ("default_64qam", BASE_SEED, 2, 1024, 14700),
            ("demo_qpsk", 7, 0, 1024, 1092),
            ("demo_64qam", 7, 3, 1024, 3276),
            ("large_seed", 0xFEDCBA9876543210, 2**32 + 5, 1024, 4900)):
        tx = build_frame(random_bits(seed, stream, frame_bits), payload)
        sent[name] = (tx, payload)
        frames.append({"name": name, "seed": seed, "stream": stream, "payload_bits": payload,
                       "frame_bits": frame_bits, "tx": join(tx)})

    counts = []
    for name, frame, flip in (
            ("no_error", "default_qpsk", []),
            ("padding_only", "default_qpsk", [4160, 4500, 4899]),
            ("two_errors_one_packet", "default_qpsk", [0, 1039]),
            ("crc_bit_only", "default_qpsk", [1030]),
            ("packet_border", "default_qpsk", [1039, 1040]),
            # This pattern is the CRC polynomial itself: the packet is wrong, but the CRC cannot see it.
            ("invisible_to_crc", "default_qpsk", [100, 104, 111, 116]),
            ("every_packet_16qam", "default_16qam", [1040 * p + 7 * p for p in range(9)]),
            ("last_packet_64qam", "default_64qam", [13 * 1040, 14 * 1040 - 1, 14 * 1040]),
            ("all_bits_wrong", "demo_qpsk", list(range(1092)))):
        tx, payload = sent[frame]
        rx = list(tx)
        for i in flip:
            rx[i] ^= 1
        counts.append({"name": name, "frame": frame, "flip": flip, **count_errors(tx, rx, payload)})
    return {"activity": "2.1", "crc": crc, "packets": packets, "frames": frames, "counts": counts}


def to_text(data):
    """One value per line. The C++ program dump_2_1 writes exactly the same format."""
    lines = [f"crc {c['name']} {len(c['bits'])} {c['crc']}" for c in data["crc"]]
    lines += [f"packets {p['payload_bits']} {p['frame_bits']} {p['packets']} {p['padding']}"
              for p in data["packets"]]
    for f in data["frames"]:
        size = f["payload_bits"] + 16
        for p in range(f["frame_bits"] // size):
            value = int(f["tx"][(p + 1) * size - 16:(p + 1) * size], 2)
            lines.append(f"frame_crc {f['name']} {p} {value:04X}")
        lines += [f"frame_bits {f['name']} {i} {f['tx'][i:i + 64]}" for i in range(0, f["frame_bits"], 64)]
    lines += ["count " + c["name"] + "".join(f" {k}={c[k]}" for k in COUNT_KEYS) for c in data["counts"]]
    return "\n".join(lines) + "\n"


def main():
    parser = argparse.ArgumentParser(description="Reference data for activity 2.1")
    parser.add_argument("--json", help="golden file with inputs and expected values")
    parser.add_argument("--text", help="expected values in the comparison format")
    args = parser.parse_args()
    self_check()
    data = build()
    if args.json:
        with open(args.json, "w", encoding="ascii", newline="\n") as f:
            f.write(json.dumps(data).replace('}, {', '},\n{').replace('": [{', '": [\n{') + "\n")
    if args.text:
        with open(args.text, "w", encoding="ascii", newline="\n") as f:
            f.write(to_text(data))
    print("Python self-check passed: CRC check value, standard-library CRC, std::mt19937_64")


if __name__ == "__main__":
    main()
