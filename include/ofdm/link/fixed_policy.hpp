// Fixed modulation policy. Always the configured modulation.
#pragma once

#include <span>

#include "ofdm/core/types.hpp"
#include "ofdm/link/ilink_adaptation_policy.hpp"

namespace ofdm {

/// Always the configured modulation.
class FixedPolicy final : public ILinkAdaptationPolicy {
public:
    explicit FixedPolicy(Modulation m) : modulation_(m) {}

    void reset() override {}
    Modulation select(std::span<const double> postSnr) override {
        (void)postSnr;
        return modulation_;
    }

private:
    Modulation modulation_;
};

}  // namespace ofdm
