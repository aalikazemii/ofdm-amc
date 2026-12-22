"""Activity 2.4: remove the cyclic prefix, forward DFT, take out the data. Spec: DFT-1, OFDM-3.

The DFT is the plain sum of the definition, without an FFT algorithm.
"""
import cmath
import math


def forward_dft(samples):
    """X[k] = 1/sqrt(N) * sum_n x[n] exp(-j 2 pi k n / N)."""
    n_fft = len(samples)
    turn = [cmath.exp(-2j * math.pi * i / n_fft) for i in range(n_fft)]
    return [sum(v * turn[k * n % n_fft] for n, v in enumerate(samples)) / math.sqrt(n_fft)
            for k in range(n_fft)]


def demodulate(layout, signal):
    """One row of n_fft values for each OFDM symbol."""
    step = layout.n_fft + layout.n_cp
    rows = []
    for m in range(layout.n_symbols):
        block = signal[m * step:(m + 1) * step]
        rows.append(forward_dft(block[layout.n_cp:]))
    return rows


def extract_data(layout, rows):
    """Data symbols in the order in which the transmitter wrote them."""
    return [row[b] for row in rows for b in layout.data_bins]
