// Monte Carlo runner over all SNR points. Spec: C10, [MC-1].
#include "ofdm/sim/monte_carlo_runner.hpp"

#include <cstdint>
#include <stdexcept>
#include <string>
#include <utility>

#include "ofdm/core/config.hpp"
#include "ofdm/core/types.hpp"
#include "ofdm/sim/link_simulator.hpp"
#include "stage_factory.hpp"

namespace ofdm {

MonteCarloRunner::MonteCarloRunner(ConfigPtr cfg) : cfg_(std::move(cfg)) {
    if (!cfg_) throw std::invalid_argument("MonteCarloRunner: null configuration");
    const SimConfig& c = *cfg_;

    requireAvailable(c);
    snrDb_ = snrPoints(c);
}

std::size_t MonteCarloRunner::pointCount() const noexcept { return snrDb_.size(); }

PointResult MonteCarloRunner::runPoint(std::size_t index) const {
    if (index >= snrDb_.size()) {
        throw std::out_of_range("MonteCarloRunner::runPoint: SNR point index out of range");
    }
    const double snrDb = snrDb_[index];
    Stages stages = makeStages(*cfg_, snrDb);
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
