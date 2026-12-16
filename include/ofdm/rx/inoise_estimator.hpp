// Noise-variance estimation. Spec: [NV-1]. Implementation: Phase 3 (WBS 3.3).
#pragma once
#include <span>

#include "ofdm/core/types.hpp"

namespace ofdm {

class INoiseVarianceEstimator {
public:
    virtual ~INoiseVarianceEstimator() = default;
    /// Mean |Y|^2 over the null bins of all symbols (or the true sigma^2 in genie mode).
    virtual double estimate(std::span<const cf64> rxGrid) const = 0;
};

}  // namespace ofdm
