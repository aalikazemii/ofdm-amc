// Monte Carlo runner over all SNR points. Spec: C10, [MC-1].
#include "ofdm/sim/monte_carlo_runner.hpp"

#include <cstdint>
#include <stdexcept>
#include <string>
#include <utility>

#include "ofdm/core/config.hpp"
#include "ofdm/core/types.hpp"
#include "ofdm/sim/link_simulator.hpp"
#include "phase2_placeholders.hpp"

namespace ofdm {

MonteCarloRunner::MonteCarloRunner(ConfigPtr cfg) : cfg_(std::move(cfg)) {
    if (!cfg_) throw std::invalid_argument("MonteCarloRunner: null configuration");
    const SimConfig& c = *cfg_;

    // Phase 2 supports only the AWGN channel, fixed modulation and the placeholder receiver.
    // In AWGN H = 1, so the perfect, zf and genie placeholders give the same result as the
    // real receiver blocks that arrive in Phase 3.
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

    snrDb_ = snrPoints(c);
}

std::size_t MonteCarloRunner::pointCount() const noexcept { return snrDb_.size(); }

PointResult MonteCarloRunner::runPoint(std::size_t index) const {
    if (index >= snrDb_.size()) {
        throw std::out_of_range("MonteCarloRunner::runPoint: SNR point index out of range");
    }
    const double snrDb = snrDb_[index];
    Stages stages = phase2::makePhase2Stages(*cfg_, snrDb);
    LinkSimulator simulator(cfg_, std::move(stages));
    return simulator.runPoint(snrDb, static_cast<std::uint64_t>(index));
}

std::vector<PointResult> MonteCarloRunner::run(
    const std::function<void(const PointResult&)>& onPoint) const {
    std::vector<PointResult> results;
    results.reserve(snrDb_.size());
    for (std::size_t i = 0; i < snrDb_.size(); ++i) {
        results.push_back(runPoint(i));
        if (onPoint) onPoint(results.back());
    }
    return results;
}

}  // namespace ofdm
