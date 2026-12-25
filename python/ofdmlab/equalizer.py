"""Activity 3.3: noise variance and one-tap equalisers. Spec: NV-1, EQ-1..4.

Special cases (rules of the Phase 3 planning document, Section 6.1):
the divisor of ZF and of the bias removal is never below `floor`; the denominator of MMSE is never below
`floor`; the noise variance in the SNR is never below 1e-30.
"""
KINDS = ("zf", "mmse", "mmse_unbiased")
SMALLEST_VARIANCE = 1e-30


def null_bin_variance(layout, rows):
    """Average power on the bins that carry nothing, over all symbols of the frame [NV-1]."""
    used = set(layout.bins)
    powers = [abs(v) ** 2 for row in rows for k, v in enumerate(row) if k not in used]
    return sum(powers) / len(powers)


def equalize(kind, received, channel, variance, floor=1e-12):
    """One value. Returns (symbol estimate, SNR)."""
    power = channel.real ** 2 + channel.imag ** 2
    matched = channel.conjugate() * received
    snr = power / max(variance, SMALLEST_VARIANCE)
    if kind == "zf":
        return matched / max(power, floor), snr
    denominator = max(power + variance, floor)
    if kind == "mmse":
        return matched / denominator, snr
    if kind == "mmse_unbiased":
        return matched / denominator * (denominator / max(power, floor)), snr
    raise ValueError(f"unknown equaliser {kind}")
