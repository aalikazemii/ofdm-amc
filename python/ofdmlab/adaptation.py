"""Activity 3.5: adaptive modulation. Spec: LA-1..5, R-1.

Error rate function and its inverse, effective SNR, switching thresholds, decision rule.
"""
import math

from .awgn import theory_ber

ORDERS = (4, 16, 64)
LOWEST_DB, HIGHEST_DB = -30.0, 50.0


def ber(order, snr):
    """f_M for a linear SNR."""
    return theory_ber(order, 10.0 * math.log10(snr)) if snr > 0 else theory_ber(order, -math.inf)


def snr_db_for_ber(order, value):
    """Inverse of f_M in dB, always between -30 and 50."""
    low, high = LOWEST_DB, HIGHEST_DB
    if value >= theory_ber(order, low):
        return low
    if value <= theory_ber(order, high):
        return high
    while True:
        middle = (low + high) / 2
        if middle in (low, high):
            return middle
        if theory_ber(order, middle) > value:
            low = middle
        else:
            high = middle


def effective_snr_db(order, snrs):
    """[LA-3] SNR of an AWGN channel with the same average bit error rate."""
    return snr_db_for_ber(order, math.fsum(ber(order, g) for g in snrs) / len(snrs))


def thresholds(target_per, margin_db, packet_bits):
    """[LA-1], [LA-2]: SNR for the target in AWGN plus the margin, for QPSK, 16-QAM, 64-QAM."""
    target = -math.expm1(math.log1p(-target_per) / packet_bits)
    return [snr_db_for_ber(m, target) + margin_db for m in ORDERS]


def decide_modulation(state, effective, limits, hysteresis):
    """[LA-4] Returns (new index, number of the rule). Index 0, 1, 2 = QPSK, 16-QAM, 64-QAM."""
    ready = [m for m in range(3) if effective[m] >= limits[m] + hysteresis]
    if ready and ready[-1] > state:
        return ready[-1], 1
    if effective[state] >= limits[state]:
        return state, 2
    return max([m for m in range(state) if effective[m] >= limits[m]], default=0), 3


class Policy:
    """State = last decision. A new policy starts with QPSK."""

    def __init__(self, limits, hysteresis):
        self.limits, self.hysteresis, self.state = limits, hysteresis, 0

    def select(self, effective):
        self.state, _ = decide_modulation(self.state, effective, self.limits, self.hysteresis)
        return ORDERS[self.state]
