"""Activity 2.1: CRC-16, packets, padding and error counting. Spec: C6, C7, CRC-1, PKT-1, PKT-2, MET-1.

A bit string is a list of 0/1 values in the order of transmission.
"""

CRC_BITS = 16
CRC_POLY = 0x1021
CRC_INIT = 0xFFFF


def crc16(bits):
    """CRC-16/CCITT-FALSE of a bit string [CRC-1]."""
    reg = CRC_INIT
    for bit in bits:
        top = reg >> 15
        reg = (reg << 1) & 0xFFFF
        if top != bit:
            reg ^= CRC_POLY
    return reg


def crc_to_bits(value):
    """The 16 CRC bits, most significant bit first."""
    return [(value >> shift) & 1 for shift in range(CRC_BITS - 1, -1, -1)]


def packets_and_padding(frame_bits, payload_bits):
    """Whole packets in one frame and the bits that remain [PKT-1]."""
    return divmod(frame_bits, payload_bits + CRC_BITS)


def build_frame(raw_bits, payload_bits):
    """Overwrite the last 16 bits of every packet with its CRC; the padding stays as it is [PKT-2]."""
    frame = list(raw_bits)
    size = payload_bits + CRC_BITS
    packets, _ = packets_and_padding(len(frame), payload_bits)
    for p in range(packets):
        start = p * size
        payload = frame[start:start + payload_bits]
        frame[start + payload_bits:start + size] = crc_to_bits(crc16(payload))
    return frame


def count_errors(sent, received, payload_bits):
    """Errors in the complete packets of one frame; the padding is ignored [MET-1]."""
    size = payload_bits + CRC_BITS
    packets, _ = packets_and_padding(len(sent), payload_bits)
    out = {"bits": packets * size, "bit_errors": 0, "packets": packets, "packet_errors": 0,
           "crc_failures": 0, "good_payload_bits": 0}
    for p in range(packets):
        a = sent[p * size:(p + 1) * size]
        b = received[p * size:(p + 1) * size]
        wrong = sum(x != y for x, y in zip(a, b))
        out["bit_errors"] += wrong
        out["crc_failures"] += crc16(b) != 0
        if wrong:
            out["packet_errors"] += 1
        else:
            out["good_payload_bits"] += payload_bits
    return out
