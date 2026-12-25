"""Activities 3.1 and 3.2: perfect CSI, LS estimation at the pilots, linear interpolation.

Spec: CH-5, EST-1, EST-2. The estimate is a list of rows, one for each OFDM symbol, with one value for
each active position. The theory at the end gives the expected error and the BER of QPSK [R-2].
"""
import cmath
import math

from .ofdm_tx import pilots


def frequencies(layout):
    """Frequency index l of every active position; negative frequencies are in the upper half of the bins."""
    return [b if b < layout.n_fft / 2 else b - layout.n_fft for b in layout.bins]


def perfect_estimate(layout, response):
    """The true channel on the active positions, the same in every symbol."""
    return [[response[b] for b in layout.bins] for _ in range(layout.n_symbols)]


def line_weights(layout):
    """For every position: (pilot number j, weight of pilot j, weight of pilot j + 1) [EST-2]."""
    freq = frequencies(layout)
    known = [f for f, b in zip(freq, layout.bins) if b in set(layout.pilot_bins)]
    out = []
    for f in freq:
        j = max([i for i, p in enumerate(known[:-1]) if p <= f])
        width = known[j + 1] - known[j]
        out.append((j, (known[j + 1] - f) / width, (f - known[j]) / width))
    return out


def ls_estimate(layout, rows):
    """Divide the received pilots by the sent ones [EST-1], then draw straight lines [EST-2]."""
    sent = pilots(len(layout.pilot_bins))
    weights = line_weights(layout)
    result = []
    for row in rows:
        at_pilots = [row[b] / c for b, c in zip(layout.pilot_bins, sent)]
        result.append([u * at_pilots[j] + v * at_pilots[j + 1] for j, u, v in weights])
    return result


def data_values(layout, estimate):
    """Estimate on the data positions, in the order of the data symbols."""
    wanted = [a for a, b in enumerate(layout.bins) if b in set(layout.data_bins)]
    return [row[a] for row in estimate for a in wanted]


def ls_error(layout, profile, sigma2, positions=None):
    """Expected |H_est - H|^2: noise part plus interpolation error, averaged over the positions."""
    freq, weights = frequencies(layout), line_weights(layout)
    known = [f for f, b in zip(freq, layout.bins) if b in set(layout.pilot_bins)]
    if positions is None:
        positions = [a for a, b in enumerate(layout.bins) if b in set(layout.data_bins)]
    noise = bias = 0.0
    for a in positions:
        j, u, v = weights[a]
        noise += (u * u + v * v) * sigma2
        for d, power in profile:
            turn = lambda f: cmath.exp(-2j * math.pi * f * d / layout.n_fft)
            bias += power * abs(u * turn(known[j]) + v * turn(known[j + 1]) - turn(freq[a])) ** 2
    return (noise + bias) / len(positions)


def fading_ber(snr_db):
    """QPSK in Rayleigh fading with perfect CSI [R-2]."""
    gamma = 10.0 ** (snr_db / 10.0)
    return 0.5 * (1.0 - math.sqrt(gamma / (2.0 + gamma)))


def fading_ber_ls(layout, profile, snr_db):
    """QPSK in Rayleigh fading with LS estimation and ZF, averaged over the data positions."""
    sigma2 = 10.0 ** (-snr_db / 10.0)
    freq, weights = frequencies(layout), line_weights(layout)
    known = [f for f, b in zip(freq, layout.bins) if b in set(layout.pilot_bins)]
    total, count = 0.0, 0
    for a, b in enumerate(layout.bins):
        if b not in set(layout.data_bins):
            continue
        j, u, v = weights[a]
        cross, power = 0j, (u * u + v * v) * sigma2
        for d, p in profile:
            turn = lambda f: cmath.exp(-2j * math.pi * f * d / layout.n_fft)
            estimate = u * turn(known[j]) + v * turn(known[j + 1])
            cross += p * turn(freq[a]) * estimate.conjugate()
            power += p * abs(estimate) ** 2
        mu = cross / math.sqrt((1.0 + sigma2) * power)
        for z in (1, -1):
            total += 0.5 * (1.0 - (mu.real + z * mu.imag) / math.sqrt(2.0 - (mu.real - z * mu.imag) ** 2))
            count += 1
    return total / count
