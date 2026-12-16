// link/icqi_estimator.hpp -- Effective SNR. Spec: [LA-3]. Implementation: Phase 3 (WBS 3.5).
#pragma once
#include <span>

#include "ofdm/core/types.hpp"

namespace ofdm {

class ICqiEstimator {
public:
    virtual ~ICqiEstimator() = default;
    /// gamma_eff,M = f_M^{-1}( mean_k f_M(gamma_k) ) in dB; f_M = exact AWGN BER of Gray M-QAM.
    virtual double effectiveSnrDb(std::span<const double> postSnr, Modulation m) const = 0;
};

}  // namespace ofdm
