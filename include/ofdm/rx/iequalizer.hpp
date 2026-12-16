// One-tap equalisation. Spec: [EQ-1..4]. Implementation: Phase 3 (WBS 3.3).
#pragma once
#include <span>

#include "ofdm/core/types.hpp"

namespace ofdm {

class IEqualizer {
public:
    virtual ~IEqualizer() = default;
    /// Y, H: data REs in data-RE order. Outputs X_hat and gamma_k = |H|^2 / noiseVar.
    virtual void equalize(std::span<const cf64> Y, std::span<const cf64> H, double noiseVar,
                          std::span<cf64> xHat, std::span<double> postSnr) const = 0;
};

}  // namespace ofdm
