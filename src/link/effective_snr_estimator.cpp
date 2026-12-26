// Effective SNR from the exact AWGN bit error rate.
#include "ofdm/link/effective_snr_estimator.hpp"

#include <cstddef>
#include <stdexcept>

#include "ofdm/link/qam_ber.hpp"

namespace ofdm {

double EffectiveSnrEstimator::effectiveSnrDb(std::span<const double> postSnr,
                                              Modulation m) const {
    if (postSnr.empty()) {
        throw std::invalid_argument("EffectiveSnrEstimator::effectiveSnrDb: no values");
    }
    double sum = 0.0;
    for (const double value : postSnr) sum += qamBer(m, value);
    return qamSnrDbForBer(m, sum / static_cast<double>(postSnr.size()));
}

}  // namespace ofdm
