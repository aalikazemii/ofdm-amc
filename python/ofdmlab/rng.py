"""Random bits of convention C10, reproduced without C++.

The simulator uses std::mt19937_64, seeded through std::seed_seq with the four 32-bit words
(seed_low, seed_high, stream_low, stream_high). Both algorithms are fixed by the C++ standard,
so Python can produce exactly the same bits. One random bit is the lowest bit of one output.
"""

M32 = 0xFFFFFFFF
M64 = 0xFFFFFFFFFFFFFFFF


def seed_seq(words, count):
    """std::seed_seq::generate: spread the input words over `count` 32-bit words."""
    s, n = len(words), count
    b = [0x8B8B8B8B] * n
    t = 11 if n >= 623 else 7 if n >= 68 else 5 if n >= 39 else 3 if n >= 7 else (n - 1) // 2
    p = (n - t) // 2
    q = p + t
    m = max(s + 1, n)

    def mix(x):
        return x ^ (x >> 27)

    for k in range(m):
        r1 = 1664525 * mix(b[k % n] ^ b[(k + p) % n] ^ b[(k - 1) % n]) & M32
        if k == 0:
            r2 = r1 + s
        elif k <= s:
            r2 = r1 + k % n + words[k - 1]
        else:
            r2 = r1 + k % n
        r2 &= M32
        b[(k + p) % n] = (b[(k + p) % n] + r1) & M32
        b[(k + q) % n] = (b[(k + q) % n] + r2) & M32
        b[k % n] = r2
    for k in range(m, m + n):
        r3 = 1566083941 * mix((b[k % n] + b[(k + p) % n] + b[(k - 1) % n]) & M32) & M32
        r4 = (r3 - k % n) & M32
        b[(k + p) % n] ^= r3
        b[(k + q) % n] ^= r4
        b[k % n] = r4
    return b


class Mt19937_64:
    """64-bit Mersenne Twister (std::mt19937_64)."""

    N, M = 312, 156
    UPPER, LOWER = 0xFFFFFFFF80000000, 0x7FFFFFFF
    A = 0xB5026F5AA96619E9

    def __init__(self, state):
        self.x = list(state)
        self.i = self.N

    @classmethod
    def from_value(cls, value):
        """Seeding with one number; used only for the self-check."""
        x = [value & M64]
        for i in range(1, cls.N):
            x.append((6364136223846793005 * (x[-1] ^ (x[-1] >> 62)) + i) & M64)
        return cls(x)

    @classmethod
    def from_seed_seq(cls, words):
        w = seed_seq(words, 2 * cls.N)
        x = [w[2 * i] | (w[2 * i + 1] << 32) for i in range(cls.N)]
        if (x[0] & cls.UPPER) == 0 and not any(x[1:]):
            x[0] = 1 << 63
        return cls(x)

    def _refill(self):
        x = self.x
        for i in range(self.N):
            y = (x[i] & self.UPPER) | (x[(i + 1) % self.N] & self.LOWER)
            x[i] = x[(i + self.M) % self.N] ^ (y >> 1) ^ (self.A if y & 1 else 0)
        self.i = 0

    def next(self):
        if self.i == self.N:
            self._refill()
        y = self.x[self.i]
        self.i += 1
        y ^= (y >> 29) & 0x5555555555555555
        y ^= (y << 17) & 0x71D67FFFEDA60000
        y ^= (y << 37) & 0xFFF7EEE000000000
        return y ^ (y >> 43)


def random_bits(seed, stream, count):
    """The first `count` bits of the stream (seed, stream)."""
    gen = Mt19937_64.from_seed_seq([seed & M32, seed >> 32, stream & M32, stream >> 32])
    return [gen.next() & 1 for _ in range(count)]
