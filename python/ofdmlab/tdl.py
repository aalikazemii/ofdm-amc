"""Activity 2.6: fading channel with delayed paths. Spec: CH-1..5."""
import cmath
import math

# 3GPP TS 36.104, Annex B: delays in ns and relative powers in dB.
TABLES = {
    "EPA": ((0, 30, 70, 90, 110, 190, 410), (0.0, -1.0, -2.0, -3.0, -8.0, -17.2, -20.8)),
    "EVA": ((0, 30, 150, 310, 370, 710, 1090, 1730, 2510), (0.0, -1.5, -1.4, -3.6, -0.6, -9.1, -7.0, -12.0, -16.9)),
    "ETU": ((0, 50, 120, 200, 230, 500, 1600, 2300, 5000), (-1.0, -1.0, -1.0, 0.0, 0.0, 0.0, -3.0, -5.0, -7.0)),
}


def profile_3gpp(name, sampling_rate):
    """[(delay in samples, power), ...] with total power 1 [CH-1]."""
    merged = {}
    for delay_ns, power_db in zip(*TABLES[name]):
        delay = math.floor(delay_ns * 1e-9 * sampling_rate + 0.5)
        merged[delay] = merged.get(delay, 0.0) + 10.0 ** (power_db / 10.0)
    total = sum(merged.values())
    return [(d, merged[d] / total) for d in sorted(merged)]


def profile_exponential(paths, decay):
    raw = [math.exp(-i / decay) for i in range(paths)]
    return [(i, p / sum(raw)) for i, p in enumerate(raw)]


def bessel_j0(x):
    """Power series; accurate for the small arguments used here."""
    term = total = 1.0
    for m in range(1, 60):
        term *= -(x / 2) ** 2 / (m * m)
        total += term
    return total


def correlation(doppler_hz, frame_time):
    """[CH-2]"""
    return bessel_j0(2 * math.pi * doppler_hz * frame_time)


class FadingChannel:
    """Block fading: the gains are constant in a frame and change between frames [CH-3]."""

    def __init__(self, profile, rho):
        self.profile, self.rho, self.gains = profile, rho, None

    def next_frame(self, stream):
        """`stream` is awgn.NoisyStream. Every path draws its real part, then its imaginary part."""
        fresh = [stream.add_noise([0j], power)[0] for _, power in self.profile]
        if self.gains is None:
            self.gains = fresh
        else:
            part = math.sqrt(1.0 - self.rho ** 2)
            self.gains = [self.rho * h + part * v for h, v in zip(self.gains, fresh)]

    def apply(self, x):
        """Sum of delayed copies; empty channel before the frame, same length as the input [CH-4]."""
        return [sum(h * x[n - d] for h, (d, _) in zip(self.gains, self.profile) if n >= d) for n in range(len(x))]

    def response(self, n_fft):
        """H[k] without any scaling [CH-5]."""
        return [sum(h * cmath.exp(-2j * math.pi * (k * d % n_fft) / n_fft)
                    for h, (d, _) in zip(self.gains, self.profile)) for k in range(n_fft)]
