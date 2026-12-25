// Stage factory implementation. Spec: Phase 3 (WBS 3.1-3.3).
#include "stage_factory.hpp"

#include <cstddef>
#include <memory>
#include <string>

#include "ofdm/channel/awgn_channel.hpp"
#include "ofdm/channel/pdp.hpp"
#include "ofdm/channel/tdl_channel.hpp"
#include "ofdm/core/conventions.hpp"
#include "ofdm/core/types.hpp"
#include "ofdm/phy/frame_layout.hpp"
#include "ofdm/phy/ofdm_demodulator.hpp"
#include "ofdm/phy/ofdm_modulator.hpp"
#include "ofdm/phy/qam_modulator.hpp"
#include "ofdm/rx/equalizers.hpp"
#include "ofdm/rx/ls_pilot_estimator.hpp"
#include "ofdm/rx/noise_estimators.hpp"
#include "ofdm/rx/perfect_csi_estimator.hpp"
#include "phase2_placeholders.hpp"

namespace ofdm {

void requireAvailable(const SimConfig& c) {
    if (c.receiver.estimator != "perfect" && c.receiver.estimator != "ls_linear") {
        throw ConfigError("receiver.estimator '" + c.receiver.estimator +
                          "' is not available yet: channel estimation needs Phase 3");
    }
    if (c.la.policy != "fixed") {
        throw ConfigError("link_adaptation.policy '" + c.la.policy +
                          "' is not available yet: adaptive modulation needs Phase 3");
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

    if (cfg.channel.type == "awgn") {
        stages.channel = std::make_unique<AwgnChannel>();
    } else if (cfg.channel.type == "tdl") {
        const Derived derived = derive(cfg);
        const PowerDelayProfile profile =
            cfg.channel.pdp == "EXP"
                ? exponentialPdp(cfg.channel.expTaps, cfg.channel.expDecaySamples)
                : samplePdp3gpp(cfg.channel.pdp, derived.fsHz);
        stages.channel = std::make_unique<TdlChannel>(profile, derived.rho);
    } else {
        throw ConfigError("channel.type '" + cfg.channel.type + "' is not available");
    }

    if (cfg.receiver.estimator == "perfect") {
        stages.estimator = std::make_unique<PerfectCsiEstimator>(*stages.channel, layout);
    } else if (cfg.receiver.estimator == "ls_linear") {
        stages.estimator = std::make_unique<LsPilotEstimator>(layout);
    } else {
        throw ConfigError("receiver.estimator '" + cfg.receiver.estimator + "' is not available");
    }

    if (cfg.receiver.noiseVariance == "genie") {
        stages.noiseEstimator = std::make_unique<GenieNoiseVarianceEstimator>(
            conv::noiseVarianceFromSnrDb(snrDb));
    } else if (cfg.receiver.noiseVariance == "null_bins") {
        stages.noiseEstimator = std::make_unique<NullBinNoiseEstimator>(layout);
    } else {
        throw ConfigError("receiver.noise_variance '" + cfg.receiver.noiseVariance +
                          "' is not available");
    }

    const double floor = cfg.receiver.zfFloor;
    if (cfg.receiver.equalizer == "zf") {
        stages.equalizer = std::make_unique<ZfEqualizer>(floor);
    } else if (cfg.receiver.equalizer == "mmse") {
        stages.equalizer = std::make_unique<MmseEqualizer>(false, floor);
    } else if (cfg.receiver.equalizer == "mmse_unbiased") {
        stages.equalizer = std::make_unique<MmseEqualizer>(true, floor);
    } else {
        throw ConfigError("receiver.equalizer '" + cfg.receiver.equalizer + "' is not available");
    }

    stages.cqi = std::make_unique<phase2::ThrowingCqiEstimator>();
    stages.policy = std::make_unique<phase2::FixedModulationPolicy>(cfg.la.fixedModulation);
    return stages;
}

}  // namespace ofdm
