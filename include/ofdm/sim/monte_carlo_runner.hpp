// Runs all SNR points of a configuration. Spec: C10, [MC-1].
#pragma once
#include <cstddef>
#include <functional>
#include <vector>

#include "ofdm/core/config.hpp"
#include "ofdm/sim/link_simulator.hpp"

namespace ofdm {

/// Creates a fresh set of stages for each SNR point and uses the point index as its RNG stream.
class MonteCarloRunner {
public:
    /// Raises ConfigError if the configuration needs a block that does not exist yet,
    /// and std::invalid_argument if cfg is null.
    explicit MonteCarloRunner(ConfigPtr cfg);

    std::size_t pointCount() const noexcept;
    /// One SNR point with new blocks and its own random stream. index < pointCount(), else std::out_of_range.
    PointResult runPoint(std::size_t index) const;
    /// All points in order. onPoint is called after each point.
    std::vector<PointResult> run(const std::function<void(const PointResult&)>& onPoint = {}) const;

private:
    ConfigPtr cfg_;
    std::vector<double> snrDb_;
};

}  // namespace ofdm
