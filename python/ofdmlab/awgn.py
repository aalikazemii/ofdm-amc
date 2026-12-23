"""Activity 2.5: AWGN channel, SNR convention, overhead and theoretical BER.

Spec: C3, C5, SNR-1, CH-4 (one path), MET-2, MET-3, R-1.
"""
import math
import random

from .qam import ENERGY, LEVELS
from .rng import M32, Mt19937_64


class NoisyStream:
    """The random stream of the simulator: bits and complex Gaussian noise from one generator.

    std::normal_distribution is not fixed by the C++ standard. This class follows the polar method
    of libstdc++, the library that GCC and Clang use on Ubuntu, so the values can be compared one by one.
    """

    def __init__(self, seed, stream):
        self.gen = Mt19937_64.from_seed_seq([seed & M32, seed >> 32, stream & M32, stream >> 32])
        self.saved = None

    def bits(self, count):
        return [self.gen.next() & 1 for _ in range(count)]

    def _uniform(self):
        return min(float(self.gen.next()) / 2.0 ** 64, 1.0 - 2.0 ** -53)

    def normal(self):
        if self.saved is not None:
            value, self.saved = self.saved, None
            return value
        while True:
            x = 2.0 * self._uniform() - 1.0
            y = 2.0 * self._uniform() - 1.0
            r2 = x * x + y * y
            if 0.0 < r2 <= 1.0:
                break
        factor = math.sqrt(-2.0 * math.log(r2) / r2)
        self.saved = x * factor
        return y * factor

    def add_noise(self, signal, variance):
        """Real and imaginary part each get half of the variance [C5]."""
        s = math.sqrt(variance / 2.0)
        out = []
        for v in signal:
            re = self.normal()
            im = self.normal()
            out.append(v + complex(s * re, s * im))
        return out


def noise_variance(snr_db):
    """[SNR-1] with E_s = 1 on every data subcarrier."""
    return 10.0 ** (-snr_db / 10.0)


def overhead(n_fft, n_active, n_cp, n_symbols, n_data, spacing_hz, payload, bits_per_symbol):
    """Share of the resources left for data, goodput and spectral efficiency without errors."""
    eta = n_data / n_active * n_fft / (n_fft + n_cp)
    frame_time = n_symbols * (n_fft + n_cp) / (n_fft * spacing_hz)
    packets = n_symbols * n_data * bits_per_symbol // (payload + 16)
    goodput = packets * payload / frame_time
    return eta, goodput, goodput / (n_active * spacing_hz)


def theory_ber(order, snr_db):
    """Exact BER of Gray-mapped QAM in AWGN, formula of Cho and Yoon [R-1]."""
    size = math.isqrt(order)
    steps = size.bit_length() - 1
    gamma = 10.0 ** (snr_db / 10.0)
    total = 0.0
    for k in range(1, steps + 1):
        for i in range(size - size // 2 ** k):
            q = i * 2 ** (k - 1)
            sign = -1 if q // size % 2 else 1
            weight = 2 ** (k - 1) - math.floor(q / size + 0.5)
            total += sign * weight * math.erfc((2 * i + 1) * math.sqrt(1.5 * gamma / (order - 1)))
    return total / (size * steps)


def theory_ber_by_levels(order, snr_db):
    """The same BER in another way: probability of every wrong level times its number of wrong bits."""
    table = sorted((level, bits) for bits, level in LEVELS[order].items())
    sigma = math.sqrt(noise_variance(snr_db) / 2.0 * ENERGY[order])
    total = 0.0
    for a, sent in table:
        for b, decided in table:
            low = -math.inf if b == table[0][0] else (b - 1 - a) / sigma
            high = math.inf if b == table[-1][0] else (b + 1 - a) / sigma
            p = 0.5 * (math.erfc(low / math.sqrt(2)) - math.erfc(high / math.sqrt(2)))
            total += p * sum(x != y for x, y in zip(sent, decided))
    return total / (len(table) * len(table[0][1]))


def equivalent_snr(order, ber):
    """SNR in dB at which theory gives this BER."""
    low, high = -20.0, 50.0
    for _ in range(80):
        middle = (low + high) / 2
        if theory_ber(order, middle) > ber:
            low = middle
        else:
            high = middle
    return low


def simulate_ber(order, snr_db, bits, seed):
    """A small simulation without OFDM: one level, noise, nearest level. Returns (bits, errors)."""
    gen = random.Random(seed)
    table = [(level, label) for label, level in LEVELS[order].items()]
    label_of = dict(table)
    top = max(label_of)
    per_axis = len(table[0][1])
    sigma = math.sqrt(noise_variance(snr_db) / 2.0 * ENERGY[order])
    count = bits // per_axis
    errors = 0
    for _ in range(count):
        level, label = table[gen.randrange(len(table))]
        value = level + gen.gauss(0.0, sigma)
        nearest = max(-top, min(top, 2 * math.floor(value / 2) + 1))
        if nearest != level:
            errors += sum(x != y for x, y in zip(label, label_of[nearest]))
    return count * per_axis, errors
