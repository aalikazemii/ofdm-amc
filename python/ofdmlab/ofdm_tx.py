"""Activity 2.3: resource grid, pilots, inverse DFT and cyclic prefix.

Spec: DFT-1, GRID-1..3, PN-1..2, OFDM-1..2. The inverse DFT is the plain sum of the definition,
without an FFT algorithm, so it shares nothing with the library that the C++ code uses.
"""
import cmath
import math


class Layout:
    """Which bin carries what. Positions a = 0..K-1 are the active subcarriers [GRID-1], [GRID-2]."""

    def __init__(self, n_fft, n_active, n_cp, n_symbols, pilot_spacing):
        self.n_fft, self.n_cp, self.n_symbols = n_fft, n_cp, n_symbols
        half = n_active // 2
        frequencies = list(range(-half, 0)) + list(range(1, half + 1))      # DC is skipped
        self.bins = [f % n_fft for f in frequencies]
        self.pilot_bins = [b for a, b in enumerate(self.bins) if a % pilot_spacing == 0]
        self.data_bins = [b for a, b in enumerate(self.bins) if a % pilot_spacing != 0]
        self.data_per_frame = n_symbols * len(self.data_bins)


def pilots(count):
    """QPSK pilots from the PN9 sequence [PN-1], [PN-2]."""
    u = [1] * 9
    while len(u) < 9 + 2 * count:
        i = len(u) - 9
        u.append(u[i + 5] ^ u[i])
    pn = u[9:]
    return [complex(1 - 2 * pn[2 * j], 1 - 2 * pn[2 * j + 1]) / math.sqrt(2) for j in range(count)]


def build_grid(layout, data):
    """One row of n_fft values for each OFDM symbol [GRID-3]."""
    known = pilots(len(layout.pilot_bins))
    source = iter(data)
    rows = []
    for _ in range(layout.n_symbols):
        row = [0j] * layout.n_fft
        for b in layout.data_bins:
            row[b] = next(source)
        for b, value in zip(layout.pilot_bins, known):
            row[b] = value
        rows.append(row)
    return rows


def inverse_dft(row):
    """x[n] = 1/sqrt(N) * sum_k X[k] exp(+j 2 pi k n / N) [OFDM-1]."""
    n_fft = len(row)
    turn = [cmath.exp(2j * math.pi * i / n_fft) for i in range(n_fft)]
    used = [(k, value) for k, value in enumerate(row) if value != 0]
    return [sum(value * turn[k * n % n_fft] for k, value in used) / math.sqrt(n_fft) for n in range(n_fft)]


def modulate(rows, n_cp):
    """Time signal of the frame: cyclic prefix and useful part of every symbol [OFDM-2]."""
    signal = []
    for row in rows:
        useful = inverse_dft(row)
        signal += useful[len(useful) - n_cp:] + useful
    return signal
