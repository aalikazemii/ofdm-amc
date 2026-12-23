"""Activity 2.7: complete simulation of a configuration file in AWGN with a fixed modulation.

Spec: MET-1..3, MC-1, MC-2, C10. The random numbers are the same as in the C++ program, so every
counter of the result file can be compared exactly. This version is slow; use it for a few frames only.
"""
import json
import math

from .awgn import NoisyStream, noise_variance
from .bit_source import build_frame, count_errors
from .ofdm_rx import demodulate, extract_data
from .ofdm_tx import Layout, build_grid, modulate
from .qam import BITS_PER_SYMBOL, decide, modulate as qam_modulate

COLUMNS = ("snr_db", "frames", "bits", "bit_errors", "ber", "packets", "packet_errors", "per", "per_ci_low",
           "per_ci_high", "goodput_bps", "spectral_efficiency", "frames_qpsk", "frames_16qam", "frames_64qam",
           "modulation_changes")
COUNTERS = ("frames", "bits", "bit_errors", "packets", "packet_errors", "frames_qpsk", "frames_16qam",
            "frames_64qam", "modulation_changes")
Z = 1.96


def wilson(errors, trials):
    """95 % interval of a rate [MC-2], from the two solutions of (p - r)^2 = z^2 r (1 - r) / n."""
    if trials == 0:
        return 0.0, 1.0
    p, q = errors / trials, Z * Z / trials
    a, b, c = 1 + q, -(2 * p + q), p * p
    root = math.sqrt(max(b * b - 4 * a * c, 0.0))
    low, high = (-b - root) / (2 * a), (-b + root) / (2 * a)
    return (0.0 if errors == 0 else low), (1.0 if errors == trials else high)


def simulate_point(config, snr_db, index):
    ofdm, sweep = config["ofdm"], config["sweep"]
    payload = config["packet"]["payload_bits_per_packet"]
    order = config["link_adaptation"]["fixed_modulation"]
    layout = Layout(ofdm["n_fft"], ofdm["n_active_subcarriers"], ofdm["n_cp"], ofdm["n_symbols_per_frame"],
                    ofdm["pilot_spacing"])
    frame_bits = layout.data_per_frame * BITS_PER_SYMBOL[order]
    stream = NoisyStream(config["seed"], index)
    total = {"bits": 0, "bit_errors": 0, "packets": 0, "packet_errors": 0, "good_payload_bits": 0}
    frames = 0
    while frames < sweep["max_frames"]:
        sent = build_frame(stream.bits(frame_bits), payload)
        signal = modulate(build_grid(layout, qam_modulate(order, sent)), layout.n_cp)
        received = stream.add_noise(signal, noise_variance(snr_db))
        data = extract_data(layout, demodulate(layout, received))
        counts = count_errors(sent, [int(b) for s in data for b in decide(order, s)], payload)
        frames += 1
        for key in total:
            total[key] += counts[key]
        if total["packet_errors"] >= sweep["min_packet_errors"] and frames >= sweep["min_frames"]:
            break
    frame_time = ofdm["n_symbols_per_frame"] * (ofdm["n_fft"] + ofdm["n_cp"]) \
        / (ofdm["n_fft"] * ofdm["subcarrier_spacing_hz"])
    goodput = total["good_payload_bits"] / (frames * frame_time)
    low, high = wilson(total["packet_errors"], total["packets"])
    return {"snr_db": snr_db, "frames": frames, "bits": total["bits"], "bit_errors": total["bit_errors"],
            "ber": total["bit_errors"] / total["bits"], "packets": total["packets"],
            "packet_errors": total["packet_errors"], "per": total["packet_errors"] / total["packets"],
            "per_ci_low": low, "per_ci_high": high, "goodput_bps": goodput,
            "spectral_efficiency": goodput / (ofdm["n_active_subcarriers"] * ofdm["subcarrier_spacing_hz"]),
            "frames_qpsk": frames * (order == 4), "frames_16qam": frames * (order == 16),
            "frames_64qam": frames * (order == 64), "modulation_changes": 0}


def simulate(path):
    """All SNR points of a configuration file, one dictionary per row of the result file."""
    with open(path, encoding="utf-8") as f:
        config = json.load(f)
    start, stop, step = config["sweep"]["snr_db"]
    count = math.floor((stop - start) / step + 1e-9) + 1
    return config, [simulate_point(config, start + i * step, i) for i in range(count)]
