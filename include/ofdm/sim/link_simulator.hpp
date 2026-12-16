// Orchestration through interfaces only (dependency injection). Constructor in Phase 1; runPoint in Phase 2 (WBS 2.7).
#pragma once
#include <array>
#include <cstdint>
#include <memory>

#include "ofdm/channel/ichannel.hpp"
#include "ofdm/core/config.hpp"
#include "ofdm/dsp/ifft_engine.hpp"
#include "ofdm/link/icqi_estimator.hpp"
#include "ofdm/link/ilink_adaptation_policy.hpp"
#include "ofdm/phy/imodulator.hpp"
#include "ofdm/phy/iofdm.hpp"
#include "ofdm/rx/ichannel_estimator.hpp"
#include "ofdm/rx/iequalizer.hpp"
#include "ofdm/rx/inoise_estimator.hpp"
#include "ofdm/sim/metrics.hpp"

namespace ofdm {

/// Every processing stage, owned by the simulator. Built by a factory from SimConfig (Phase 2).
struct Stages {
    std::array<std::unique_ptr<IModulator>, kNumModulations> modulators;   // index: modulationIndex()
    std::unique_ptr<IOfdmModulator> ofdmTx;
    std::unique_ptr<IOfdmDemodulator> ofdmRx;
    std::unique_ptr<IChannel> channel;
    std::unique_ptr<IChannelEstimator> estimator;
    std::unique_ptr<INoiseVarianceEstimator> noiseEstimator;
    std::unique_ptr<IEqualizer> equalizer;
    std::unique_ptr<ICqiEstimator> cqi;
    std::unique_ptr<ILinkAdaptationPolicy> policy;
};

struct PointResult {
    double snrDb = 0.0;
    LinkMetrics metrics;
    std::array<std::int64_t, kNumModulations> usage{};   // frames per modulation
};

class LinkSimulator {
public:
    /// Throws std::invalid_argument naming the first missing stage, or if cfg is null.
    LinkSimulator(ConfigPtr cfg, Stages stages);

    /// Runs one SNR point (spec Algorithm 1). Declared now, defined in Phase 2 (WBS 2.7).
    PointResult runPoint(double snrDb, std::uint64_t pointIndex);

    const SimConfig& config() const noexcept { return *cfg_; }

private:
    ConfigPtr cfg_;
    Stages stages_;
};

}  // namespace ofdm
