// Stage factory implementation. Spec: Phase 3 (WBS 3.1-3.3).
#include "stage_factory.hpp"

#include <cstddef>
#include <memory>
#include <string>

#include "ofdm/channel/awgn_channel.hpp"
#include "ofdm/core/conventions.hpp"
#include "ofdm/core/types.hpp"
#include "ofdm/phy/frame_layout.hpp"
#include "ofdm/phy/ofdm_demodulator.hpp"
#include "ofdm/phy/ofdm_modulator.hpp"
#include "ofdm/phy/qam_modulator.hpp"
#include "ofdm/rx/perfect_csi_estimator.hpp"
#include "phase2_placeholders.hpp"

namespace ofdm {

void requireAvailable(const SimConfig& c) {
    if (c.channel.type != "awgn") {
        throw ConfigError("channel.type '" + c.channel.type +
                          "' is not available yet: it needs the receiver of Phase 3");
    }
    if (c.la.policy != "fixed") {
        throw ConfigError("link_adaptation.policy '" + c.la.policy +
                          "' is not available yet: adaptive modulation needs Phase 3");
    }
    if (c.receiver.estimator != "perfect") {
        throw ConfigError("receiver.estimator '" + c.receiver.estimator +
                          "' is not available yet: channel estimation needs Phase 3");
    }
    if (c.receiver.equalizer != "zf") {
        throw ConfigError("receiver.equalizer '" + c.receiver.equalizer +
                          "' is not available yet: equalisation needs Phase 3");
    }
    if (c.receiver.noiseVariance != "genie") {
        throw ConfigError("receiver.noise_variance '" + c.receiver.noiseVariance +
                          "' is not available yet: noise variance estimation needs Phase 3");
    }
}

Stages makeStages(const SimConfig& cfg, double snrDb) {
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
    stages.estimator = std::make_unique<PerfectCsiEstimator>(*stages.channel, layout);
    stages.noiseEstimator =
        std::make_unique<phase2::GenieNoiseVarianceEstimator>(conv::noiseVarianceFromSnrDb(snrDb));
    stages.equalizer = std::make_unique<phase2::IdentityEqualizer>();
    stages.cqi = std::make_unique<phase2::ThrowingCqiEstimator>();
    stages.policy = std::make_unique<phase2::FixedModulationPolicy>(cfg.la.fixedModulation);
    return stages;
}

}  // namespace ofdm
