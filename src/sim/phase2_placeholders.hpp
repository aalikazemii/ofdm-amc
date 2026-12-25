// Phase 2 placeholder receiver and link-adaptation blocks. Spec: section 4 of activity 2.7.
#pragma once
#include <algorithm>
#include <cstddef>
#include <memory>
#include <span>
#include <stdexcept>

#include "ofdm/channel/awgn_channel.hpp"
#include "ofdm/core/config.hpp"
#include "ofdm/core/conventions.hpp"
#include "ofdm/core/types.hpp"
#include "ofdm/link/icqi_estimator.hpp"
#include "ofdm/link/ilink_adaptation_policy.hpp"
#include "ofdm/phy/frame_layout.hpp"
#include "ofdm/phy/ofdm_demodulator.hpp"
#include "ofdm/phy/ofdm_modulator.hpp"
#include "ofdm/phy/qam_modulator.hpp"
#include "ofdm/rx/ichannel_estimator.hpp"
#include "ofdm/rx/iequalizer.hpp"
#include "ofdm/rx/inoise_estimator.hpp"
#include "ofdm/sim/link_simulator.hpp"

namespace ofdm::phase2 {

/// Phase 2 placeholder; replaced by activity 3.5 (CQI estimation).
class ThrowingCqiEstimator final : public ICqiEstimator {
public:
    double effectiveSnrDb(std::span<const double> postSnr, Modulation m) const override {
        (void)postSnr;
        (void)m;
        throw std::logic_error("Phase 2 CQI estimator is a placeholder");
    }
};

/// Phase 2 placeholder; replaced by activity 3.5 (link adaptation).
class FixedModulationPolicy final : public ILinkAdaptationPolicy {
public:
    explicit FixedModulationPolicy(Modulation modulation) : modulation_(modulation) {}

    void reset() override {}
    Modulation select(std::span<const double> postSnr) override {
        (void)postSnr;
        return modulation_;
    }

private:
    Modulation modulation_;
};

}  // namespace ofdm::phase2
