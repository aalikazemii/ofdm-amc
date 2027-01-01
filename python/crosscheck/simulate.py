"""Independent simulation of the link in NumPy (activity 4.1).

Written from the equations of the specification. It shares no code, no random numbers and no data with the
C++ program or with the package ofdmlab. Many frames are simulated at the same time, one per row of the arrays.
"""
import math

import numpy as np
from scipy.special import erfc, j0

N, K, CP, SYMBOLS, SPACING = 256, 200, 18, 14, 8
PAYLOAD, PACKET = 1024, 1040
FRAME_S = SYMBOLS * (N + CP) / (N * 15000.0)
ORDERS = (4, 16, 64)
PACKETS = {4: 4, 16: 9, 64: 14}
EPA_NS, EPA_DB = (0, 30, 70, 90, 110, 190, 410), (0.0, -1.0, -2.0, -3.0, -8.0, -17.2, -20.8)

FREQUENCY = np.concatenate([np.arange(-K // 2, 0), np.arange(1, K // 2 + 1)])     # without the carrier at 0
PILOT = np.arange(0, K, SPACING)
DATA = np.setdiff1d(np.arange(K), PILOT)
EMPTY = np.setdiff1d(np.arange(N), FREQUENCY % N)
PILOT_VALUES = np.where(np.arange(len(PILOT)) % 2, 1, -1) * (1 + 1j) / math.sqrt(2)


def epa():
    """Delays in samples and powers with the sum 1."""
    delay = np.rint(np.array(EPA_NS) * 1e-9 * N * 15000.0).astype(int)
    power = np.bincount(delay, 10.0 ** (np.array(EPA_DB) / 10))
    return np.flatnonzero(power), power[power > 0] / power.sum()


def to_levels(bits):
    """Gray-coded bits (last axis) to the levels ..., -3, -1, 1, 3, ..."""
    binary = np.bitwise_xor.accumulate(bits, axis=-1)
    n = bits.shape[-1]
    return 2 * (binary @ (1 << np.arange(n - 1, -1, -1))) - (2 ** n - 1)


def to_bits(values, n):
    """Nearest level, then its Gray-coded bits."""
    index = np.clip(np.rint((values + 2 ** n - 1) / 2), 0, 2 ** n - 1).astype(np.int64)
    gray = index ^ (index >> 1)
    return (gray[..., None] >> np.arange(n - 1, -1, -1)) & 1


def transmit_receive(rng, order, gains, delays, snr_db, estimate, noise_factor=1.0):
    """One frame for each row of `gains`. Returns (wrong bits, SNR of every data symbol)."""
    frames, width = len(gains), int(math.log2(order))
    half, scale = width // 2, math.sqrt(2 * (order - 1) / 3)
    variance = noise_factor * 10.0 ** (-snr_db / 10)
    bits = rng.integers(0, 2, (frames, SYMBOLS, len(DATA), width))
    points = (to_levels(bits[..., :half]) + 1j * to_levels(bits[..., half:])) / scale

    grid = np.zeros((frames, SYMBOLS, N), complex)
    grid[:, :, FREQUENCY[DATA] % N] = points
    grid[:, :, FREQUENCY[PILOT] % N] = PILOT_VALUES
    time = np.fft.ifft(grid, norm="ortho")
    sent = np.concatenate([time[..., -CP:], time], axis=-1).reshape(frames, -1)
    received = np.zeros_like(sent)
    for gain, delay in zip(gains.T, delays):
        received[:, delay:] += gain[:, None] * sent[:, :sent.shape[1] - delay]
    received += math.sqrt(variance / 2) * (rng.standard_normal(sent.shape) + 1j * rng.standard_normal(sent.shape))
    spectrum = np.fft.fft(received.reshape(frames, SYMBOLS, N + CP)[..., CP:], norm="ortho")

    if estimate:
        at_pilots = spectrum[:, :, FREQUENCY[PILOT] % N] / PILOT_VALUES
        left = np.clip(np.searchsorted(FREQUENCY[PILOT], FREQUENCY[DATA], side="right") - 1, 0, len(PILOT) - 2)
        f0, f1 = FREQUENCY[PILOT][left], FREQUENCY[PILOT][left + 1]
        weight = (FREQUENCY[DATA] - f0) / (f1 - f0)
        channel = at_pilots[..., left] * (1 - weight) + at_pilots[..., left + 1] * weight
        noise = (np.abs(spectrum[:, :, EMPTY]) ** 2).mean(axis=(1, 2))[:, None]
    else:
        one = gains @ np.exp(-2j * np.pi * np.outer(delays, FREQUENCY[DATA]) / N)
        channel = np.repeat(one[:, None, :], SYMBOLS, axis=1)
        noise = variance
    power = np.abs(channel) ** 2
    equalised = scale * spectrum[:, :, FREQUENCY[DATA] % N] * channel.conj() / power
    decided = np.concatenate([to_bits(equalised.real, half), to_bits(equalised.imag, half)], axis=-1)
    return (decided != bits).reshape(frames, -1), power.reshape(frames, -1) / noise


def count(wrong, order):
    """Wrong payload bits and wrong packets of every frame."""
    packets = wrong[:, :PACKETS[order] * PACKET].reshape(len(wrong), PACKETS[order], PACKET)
    return packets[:, :, :PAYLOAD].sum(axis=(1, 2)), packets.any(axis=2).sum(axis=1)


def bit_error_rate(order, snr):
    """Exact bit error rate of Gray-coded QAM in AWGN, from the probability of every level and every decision."""
    n = int(math.log2(order)) // 2
    levels = 2 ** n
    value = 2 * np.arange(levels) - (levels - 1)
    gray = np.arange(levels) ^ (np.arange(levels) >> 1)
    root = np.sqrt(np.asarray(snr, float)[..., None] * 3 / (2 * (order - 1)))
    total = 0.0
    for sent in range(levels):
        # probability to be above each limit between two levels
        above = 0.5 * erfc((value[1:] - 1 - value[sent]) * root)
        above = np.concatenate([np.ones_like(above[..., :1]), above, np.zeros_like(above[..., :1])], axis=-1)
        # differences of small numbers: use the mirrored value below the sent level
        below = 0.5 * erfc((value[sent] - value[1:] + 1) * root)
        below = np.concatenate([np.zeros_like(below[..., :1]), below, np.ones_like(below[..., :1])], axis=-1)
        for got in range(levels):
            wrong = bin(gray[sent] ^ gray[got]).count("1")
            if wrong:
                p = above[..., got] - above[..., got + 1] if got > sent else below[..., got + 1] - below[..., got]
                total = total + wrong * p
    return total / (levels * n)


class LinkAdaptation:
    """Effective SNR, thresholds and decision rule for many independent links."""

    def __init__(self, links, margin_db=3.0, hysteresis_db=1.0, target=0.10):
        self.axis = np.linspace(-30.0, 50.0, 16001)
        self.curve = {m: -np.log(np.maximum(bit_error_rate(m, 10.0 ** (self.axis / 10)), 1e-300)) for m in ORDERS}
        wanted = -math.log(1 - (1 - target) ** (1 / PACKET))
        self.limits = np.array([np.interp(wanted, self.curve[m], self.axis) for m in ORDERS]) + margin_db
        self.hysteresis, self.state = hysteresis_db, np.zeros(links, int)

    def effective(self, order, snr):
        # bit error rate from the stored curve (steps of 0.005 dB): much faster than the exact sum
        rate = np.exp(-np.interp(10.0 * np.log10(np.maximum(snr, 1e-3)), self.axis, self.curve[order]))
        mean = np.maximum(rate.mean(axis=1), 1e-300)
        return np.interp(-np.log(mean), self.curve[order], self.axis)

    def decide(self, quality):
        new = np.zeros_like(self.state)
        for link, (state, q) in enumerate(zip(self.state, quality)):
            up = [m for m in range(state + 1, 3) if q[m] >= self.limits[m] + self.hysteresis]
            if up:
                new[link] = up[-1]
            elif q[state] >= self.limits[state]:
                new[link] = state
            else:
                new[link] = max([m for m in range(state) if q[m] >= self.limits[m]], default=0)
        self.state = new
        return new


def fixed_link(seed, order, snr_db, frames, fading, noise_factor=1.0, batch=200):
    """Independent frames with a fixed modulation. Wrong payload bits of every frame."""
    rng, result = np.random.default_rng(seed), []
    delays, powers = epa()
    for first in range(0, frames, batch):
        n = min(batch, frames - first)
        if fading:
            gains = complex_normal(rng, n, powers)
            wrong, _ = transmit_receive(rng, order, gains, delays, snr_db, True, noise_factor)
        else:
            wrong, _ = transmit_receive(rng, order, np.ones((n, 1)), [0], snr_db, False, noise_factor)
        result.append(count(wrong, order)[0])
    return np.concatenate(result)


def complex_normal(rng, rows, powers):
    shape = (rows, len(powers))
    return (rng.standard_normal(shape) + 1j * rng.standard_normal(shape)) * np.sqrt(powers / 2)


def adaptive_link(seed, snr_db, frames, links=400, warm_up=10, delay=1, margin_db=3.0, doppler_hz=70.0):
    """Adaptive modulation on EPA for many independent links. Returns (packets, wrong packets) of every link."""
    rng = np.random.default_rng(seed)
    delays, powers = epa()
    rho = j0(2 * np.pi * doppler_hz * FRAME_S)
    gains = complex_normal(rng, links, powers)
    control = LinkAdaptation(links, margin_db)
    waiting = [np.zeros(links, int) for _ in range(delay)]
    packets, lost = np.zeros(links), np.zeros(links)
    for frame in range(warm_up + frames // links):
        if frame:
            gains = rho * gains + math.sqrt(1 - rho ** 2) * complex_normal(rng, links, powers)
        used, quality = waiting.pop(0), np.zeros((links, 3))
        for index, order in enumerate(ORDERS):
            rows = np.flatnonzero(used == index)
            if len(rows) == 0:
                continue
            wrong, snr = transmit_receive(rng, order, gains[rows], delays, snr_db, True)
            if frame >= warm_up:
                packets[rows] += PACKETS[order]
                lost[rows] += count(wrong, order)[1]
            quality[rows] = np.stack([control.effective(m, snr) for m in ORDERS], axis=1)
        waiting.append(control.decide(quality))
    return packets, lost
