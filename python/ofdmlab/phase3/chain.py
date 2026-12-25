"""Cases shared by the reference data of activities 3.1 to 3.3: frames through a fading channel with noise."""
from ..awgn import NoisyStream, noise_variance
from ..bit_source import build_frame
from ..ofdm_rx import demodulate
from ..ofdm_tx import Layout, build_grid, modulate
from ..phase2.golden_2_3 import DEFAULT, DEMO, FIELDS
from ..qam import BITS_PER_SYMBOL, modulate as qam_modulate
from ..tdl import FadingChannel, correlation, profile_3gpp, profile_exponential

FS_DEFAULT = 3.84e6
T_DEFAULT = 14 * 274 / FS_DEFAULT
WIDE = (256, 200, 18, 14, 4)            # default configuration with pilot spacing 4

# name, profile, rho, shape, modulation, SNR in dB, seed, stream, frames
CASES = (
    ("epa_qpsk", "EPA", correlation(70.0, T_DEFAULT), DEFAULT, 4, 10.0, 20261226, 0, 3),
    ("eva_64qam", "EVA", 0.0, DEFAULT, 64, 25.0, 20261226, 1, 3),
    ("eva_spacing4_16qam", "EVA", 0.5, WIDE, 16, 20.0, 20261226, 2, 2),
    ("demo_16qam", "EXP", 0.9, DEMO, 16, 15.0, 7, 3, 3),
)


def require(ok, what):
    if not ok:
        raise SystemExit(f"Python self-check failed: {what}")


def profile_of(name):
    return profile_exponential(5, 1.5) if name == "EXP" else profile_3gpp(name, FS_DEFAULT)


def header(case):
    name, profile, rho, shape, order, snr_db, seed, stream, frames = case
    return {"name": name, "profile": profile, "rho": rho, **dict(zip(FIELDS, shape)), "modulation": order,
            "snr_db": snr_db, "seed": seed, "stream": stream, "payload_bits": 1024, "frame_count": frames}


def run(case, with_signal=True):
    """Yields (layout, true response, received rows) for every frame of the case.

    Order of the random draws: channel gains, bits, noise. Without signal only the gains are drawn.
    """
    _, profile, rho, shape, order, snr_db, seed, stream, frames = case
    layout = Layout(*shape)
    gen = NoisyStream(seed, stream)
    channel = FadingChannel(profile_of(profile), rho)
    for _ in range(frames):
        channel.next_frame(gen)
        rows = None
        if with_signal:
            sent = build_frame(gen.bits(layout.data_per_frame * BITS_PER_SYMBOL[order]), 1024)
            signal = channel.apply(modulate(build_grid(layout, qam_modulate(order, sent)), layout.n_cp))
            rows = demodulate(layout, gen.add_noise(signal, noise_variance(snr_db)))
        yield layout, channel.response(layout.n_fft), rows
