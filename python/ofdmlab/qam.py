"""Activity 2.2: Gray-mapped QPSK, 16-QAM and 64-QAM. Spec: C4, C6, MAP-1, MAP-2.

This version is simple on purpose. The mapper reads the level table of the specification, and the
decision searches all points for the nearest one. The C++ code calculates both in another way.
"""
import math

# Bits of one axis -> level, copied from the table of Step 2 in the specification.
LEVELS = {
    4: {"0": -1, "1": +1},
    16: {"00": -3, "01": -1, "11": +1, "10": +3},
    64: {"000": -7, "001": -5, "011": -3, "010": -1, "110": +1, "111": +3, "101": +5, "100": +7},
}
ENERGY = {4: 2, 16: 10, 64: 42}
BITS_PER_SYMBOL = {4: 2, 16: 4, 64: 6}


def point(order, label):
    """Symbol of one group of bits, given as text such as "1011" [MAP-1]."""
    half = len(label) // 2
    scale = math.sqrt(ENERGY[order])
    return complex(LEVELS[order][label[:half]] / scale, LEVELS[order][label[half:]] / scale)


def constellation(order):
    """All points in the order of their labels: [(label, symbol), ...]."""
    k = BITS_PER_SYMBOL[order]
    labels = [format(i, f"0{k}b") for i in range(order)]
    return [(label, point(order, label)) for label in labels]


def modulate(order, bits):
    """Bits (list of 0/1) to symbols."""
    k = BITS_PER_SYMBOL[order]
    text = "".join(map(str, bits))
    return [point(order, text[i:i + k]) for i in range(0, len(text), k)]


def decide(order, symbol):
    """Label of the nearest constellation point [MAP-2]. Very large values are limited first."""
    x = complex(max(-10.0, min(10.0, symbol.real)), max(-10.0, min(10.0, symbol.imag)))
    return min(constellation(order), key=lambda p: abs(p[1] - x))[0]
