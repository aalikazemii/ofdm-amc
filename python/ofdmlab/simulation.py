"""Activities 2.7, 3.3 and 3.5: complete simulation of a configuration file.

Channel: AWGN or fading. Receiver: perfect CSI or LS, ZF or MMSE, true or measured noise variance.
Modulation: fixed, or adaptive with a feedback delay of 0 (genie), 1 or more frames.
Spec: LA-1..5, MET-1..3, MC-1, MC-2, C10. The random numbers are the same as in the C++ program, so every
counter of the result file can be compared exactly. This version is slow; use it for a few frames only.
"""
import json
import math

from .adaptation import ORDERS, Policy, effective_snr_db, thresholds
from .awgn import NoisyStream, noise_variance
from .bit_source import build_frame, count_errors
from .equalizer import equalize, null_bin_variance
from .estimation import data_values, ls_estimate, perfect_estimate
from .ofdm_rx import demodulate, extract_data
from .ofdm_tx import Layout, build_grid, modulate
from .qam import BITS_PER_SYMBOL, decide, modulate as qam_modulate
from .tdl import FadingChannel, correlation, profile_3gpp, profile_exponential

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


def make_channel(config, frame_time):
    """None for AWGN, otherwise the fading channel of the configuration."""
    c, ofdm = config["channel"], config["ofdm"]
    if c["type"] == "awgn":
        return None
    if c["pdp"] == "EXP":
        profile = profile_exponential(c["exp_taps"], c["exp_decay_samples"])
    else:
        profile = profile_3gpp(c["pdp"], ofdm["n_fft"] * ofdm["subcarrier_spacing_hz"])
    rho = c["rho"] if c.get("rho", -1.0) >= 0 else correlation(c["doppler_hz"], frame_time)
    return FadingChannel(profile, rho)


def receive(config, layout, rows, channel, variance):
    """(equalised symbol, SNR) of every data symbol of one frame."""
    r = config["receiver"]
    response = channel.response(layout.n_fft) if channel else [1.0 + 0j] * layout.n_fft
    if r["estimator"] == "perfect":
        estimate = perfect_estimate(layout, response)
    else:
        estimate = ls_estimate(layout, rows)
    if r["noise_variance"] == "null_bins":
        variance = null_bin_variance(layout, rows)
    return [equalize(r["equalizer"], y, h, variance, r.get("zf_floor", 1e-12))
            for y, h in zip(extract_data(layout, rows), data_values(layout, estimate))]


def genie_snr(layout, channel, variance):
    """True SNR on the data subcarriers. All symbols of a frame have the same channel."""
    if channel is None:
        return [1.0 / variance] * len(layout.data_bins)
    response = channel.response(layout.n_fft)
    return [abs(response[b]) ** 2 / variance for b in layout.data_bins]


def simulate_point(config, snr_db, index, trace=None):
    """One row of the result file. `trace` receives (modulation, effective SNRs) of every frame."""
    ofdm, sweep = config["ofdm"], config["sweep"]
    payload = config["packet"]["payload_bits_per_packet"]
    link = config["link_adaptation"]
    adaptive, delay = link["policy"] == "threshold", link.get("feedback_delay_frames", 1)
    order = 4 if adaptive else link["fixed_modulation"]
    policy = Policy(thresholds(link["target_per"], link["margin_db"], payload + 16), link["hysteresis_db"]) \
        if adaptive else None
    waiting = [4] * delay                    # modulations of the next frames [LA-5]
    used, changes = {4: 0, 16: 0, 64: 0}, 0
    layout = Layout(ofdm["n_fft"], ofdm["n_active_subcarriers"], ofdm["n_cp"], ofdm["n_symbols_per_frame"],
                    ofdm["pilot_spacing"])
    stream = NoisyStream(config["seed"], index)
    frame_time = ofdm["n_symbols_per_frame"] * (ofdm["n_fft"] + ofdm["n_cp"]) \
        / (ofdm["n_fft"] * ofdm["subcarrier_spacing_hz"])
    channel = make_channel(config, frame_time)
    total = {"bits": 0, "bit_errors": 0, "packets": 0, "packet_errors": 0, "good_payload_bits": 0}
    frames = 0
    while frames < sweep["max_frames"]:
        if channel:
            channel.next_frame(stream)
        effective = None
        if adaptive and delay == 0:
            snrs = genie_snr(layout, channel, noise_variance(snr_db))
            effective = [effective_snr_db(m, snrs) for m in ORDERS]
            new = policy.select(effective)
            changes += frames > 0 and new != order
            order = new
        elif adaptive:
            order = waiting.pop(0)
        sent = build_frame(stream.bits(layout.data_per_frame * BITS_PER_SYMBOL[order]), payload)
        signal = modulate(build_grid(layout, qam_modulate(order, sent)), layout.n_cp)
        if channel:
            signal = channel.apply(signal)
        received = stream.add_noise(signal, noise_variance(snr_db))
        data = receive(config, layout, demodulate(layout, received), channel, noise_variance(snr_db))
        counts = count_errors(sent, [int(b) for s, _ in data for b in decide(order, s)], payload)
        frames += 1
        used[order] += 1
        if adaptive and delay > 0:
            effective = [effective_snr_db(m, [g for _, g in data]) for m in ORDERS]
            waiting.append(policy.select(effective))
            changes += waiting[0] != order   # the change to the next frame is counted here
        if trace is not None:
            trace.append((order, effective))
        for key in total:
            total[key] += counts[key]
        if total["packet_errors"] >= sweep["min_packet_errors"] and frames >= sweep["min_frames"]:
            break
    goodput = total["good_payload_bits"] / (frames * frame_time)
    low, high = wilson(total["packet_errors"], total["packets"])
    return {"snr_db": snr_db, "frames": frames, "bits": total["bits"], "bit_errors": total["bit_errors"],
            "ber": total["bit_errors"] / total["bits"], "packets": total["packets"],
            "packet_errors": total["packet_errors"], "per": total["packet_errors"] / total["packets"],
            "per_ci_low": low, "per_ci_high": high, "goodput_bps": goodput,
            "spectral_efficiency": goodput / (ofdm["n_active_subcarriers"] * ofdm["subcarrier_spacing_hz"]),
            "frames_qpsk": used[4], "frames_16qam": used[16], "frames_64qam": used[64], "modulation_changes": changes}


def simulate(path, traces=None):
    """All SNR points of a configuration file, one dictionary per row of the result file.

    `traces` receives one list for each point, see simulate_point.
    """
    with open(path, encoding="utf-8") as f:
        config = json.load(f)
    start, stop, step = config["sweep"]["snr_db"]
    count = math.floor((stop - start) / step + 1e-9) + 1
    rows = []
    for i in range(count):
        trace = [] if traces is not None else None
        rows.append(simulate_point(config, start + i * step, i, trace))
        if traces is not None:
            traces.append(trace)
    return config, rows
