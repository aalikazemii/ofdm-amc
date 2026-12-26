// Effective SNR from the exact AWGN bit error rate. Spec: [LA-3].
#pragma once

#include <span>

#include "ofdm/link/icqi_estimator.hpp"

namespace ofdm {

/// SNR of an AWGN channel with the same average bit error rate. Spec: [LA-3].
class EffectiveSnrEstimator final : public ICqiEstimator {
public:
    /// qamSnrDbForBer(m, average of qamBer(m, g) over all values). No values: std::invalid_argument.
    double effectiveSnrDb(std::span<const double> postSnr, Modulation m) const override;
};

}  // namespace ofdm
