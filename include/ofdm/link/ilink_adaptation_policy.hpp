// link/ilink_adaptation_policy.hpp -- Threshold policy. Spec: [LA-4]. Implementation: Phase 3 (WBS 3.5).
#pragma once
#include <span>

#include "ofdm/core/types.hpp"

namespace ofdm {

class ILinkAdaptationPolicy {
public:
    virtual ~ILinkAdaptationPolicy() = default;
    virtual void reset() = 0;                                         // state <- QPSK
    virtual Modulation select(std::span<const double> postSnr) = 0;   // called once per frame
};

}  // namespace ofdm
