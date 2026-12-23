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

/// Phase 2 placeholder; replaced by activities 3.1/3.2 (channel estimation).
/// In AWGN H = 1, so writing 1 everywhere matches the real estimator.
class IdealChannelEstimator final : public IChannelEstimator {
public:
    void estimate(std::span<const cf64> rxGrid, std::span<cf64> hEst) override {
        (void)rxGrid;
        std::fill(hEst.begin(), hEst.end(), cf64{1.0, 0.0});
    }
};

/// Phase 2 placeholder; replaced by activity 3.3 (noise-variance estimation).
class GenieNoiseVarianceEstimator final : public INoiseVarianceEstimator {
public:
    explicit GenieNoiseVarianceEstimator(double variance) : variance_(variance) {}

    double estimate(std::span<const cf64> rxGrid) const override {
        (void)rxGrid;
        return variance_;
    }

private:
    double variance_;
};

/// Phase 2 placeholder; replaced by activity 3.3 (equalisation).
class IdentityEqualizer final : public IEqualizer {
public:
    void equalize(std::span<const cf64> Y, std::span<const cf64> H, double noiseVar,
                  std::span<cf64> xHat, std::span<double> postSnr) const override {
        (void)H;
        if (Y.size() != xHat.size() || Y.size() != postSnr.size()) {
            throw std::invalid_argument("Phase 2 equalizer requires equal input and output sizes");
        }
        std::copy(Y.begin(), Y.end(), xHat.begin());
        std::fill(postSnr.begin(), postSnr.end(), 1.0 / noiseVar);
    }
};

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

/// Builds the complete Phase 2 AWGN stages for one SNR point.
/// The placeholder receiver blocks give the same result as the Phase 3 blocks because H = 1.
inline Stages makePhase2Stages(const SimConfig& cfg, double snrDb) {
    Stages stages;
    constexpr Modulation modulations[kNumModulations] = {Modulation::QPSK, Modulation::QAM16,
                                                         Modulation::QAM64};
    for (int i = 0; i < kNumModulations; ++i) {
        stages.modulators[static_cast<std::size_t>(i)] =
            std::make_unique<QamModulator>(modulations[i]);
    }
    const FrameLayout layout(cfg.ofdm);
    stages.ofdmTx = std::make_unique<OfdmModulator>(layout);
    stages.ofdmRx = std::make_unique<OfdmDemodulator>(layout);
    stages.channel = std::make_unique<AwgnChannel>();
    stages.estimator = std::make_unique<IdealChannelEstimator>();
    stages.noiseEstimator =
        std::make_unique<GenieNoiseVarianceEstimator>(conv::noiseVarianceFromSnrDb(snrDb));
    stages.equalizer = std::make_unique<IdentityEqualizer>();
    stages.cqi = std::make_unique<ThrowingCqiEstimator>();
    stages.policy = std::make_unique<FixedModulationPolicy>(cfg.la.fixedModulation);
    return stages;
}

}  // namespace ofdm::phase2
