// Exact AWGN bit error rate of Gray-mapped square QAM and its inverse.
#include "ofdm/link/qam_ber.hpp"

#include <cmath>
#include <stdexcept>

namespace ofdm {
namespace {

int sideLength(Modulation m) {
    switch (m) {
        case Modulation::QPSK: return 2;
        case Modulation::QAM16: return 4;
        case Modulation::QAM64: return 8;
    }
    throw std::invalid_argument("qamBer: invalid modulation");
}

int log2Int(int value) {
    int bits = 0;
    while (value > 1) {
        value >>= 1;
        ++bits;
    }
    return bits;
}

}  // namespace

double qamBer(Modulation m, double snrLinear) {
    const int L = sideLength(m);
    if (std::isnan(snrLinear) || snrLinear < 0.0) {
        throw std::invalid_argument("qamBer: SNR must be non-negative and not NaN");
    }
    if (std::isinf(snrLinear)) return 0.0;

    const int M = order(m);
    const int n = log2Int(L);
    const double scale = std::sqrt(3.0 * snrLinear / (2.0 * static_cast<double>(M - 1)));
    double sum = 0.0;
    for (int k = 1; k <= n; ++k) {
        const int step = 1 << (k - 1);
        const int last = L - L / (1 << k) - 1;
        for (int i = 0; i <= last; ++i) {
            const int q = i * step;
            const double qd = static_cast<double>(q);
            const double sign = (static_cast<int>(std::floor(qd / static_cast<double>(L))) % 2 == 0)
                                    ? 1.0
                                    : -1.0;
            const double weight =
                sign * (static_cast<double>(step) -
                        std::floor(qd / static_cast<double>(L) + 0.5));
            sum += weight * std::erfc(static_cast<double>(2 * i + 1) * scale);
        }
    }
    return sum / (static_cast<double>(L) * static_cast<double>(n));
}

double qamSnrDbForBer(Modulation m, double ber) {
    (void)sideLength(m);
    if (std::isnan(ber) || ber < 0.0) {
        throw std::invalid_argument("qamSnrDbForBer: BER must be non-negative and not NaN");
    }
    constexpr double kMinDb = -30.0;
    constexpr double kMaxDb = 50.0;
    if (ber >= qamBer(m, std::pow(10.0, kMinDb / 10.0))) return kMinDb;
    if (ber <= qamBer(m, std::pow(10.0, kMaxDb / 10.0))) return kMaxDb;

    double lo = kMinDb;
    double hi = kMaxDb;
    for (int step = 0; step < 80; ++step) {
        const double mid = lo + (hi - lo) / 2.0;
        if (mid == lo || mid == hi) break;
        if (qamBer(m, std::pow(10.0, mid / 10.0)) > ber) {
            lo = mid;
        } else {
            hi = mid;
        }
    }
    return lo + (hi - lo) / 2.0;
}

}  // namespace ofdm
