// LS estimation at the pilots, linear interpolation over the frequency index. Spec: [EST-1], [EST-2].
#pragma once
#include <cstddef>
#include <span>
#include <vector>

#include "ofdm/core/types.hpp"
#include "ofdm/phy/frame_layout.hpp"
#include "ofdm/rx/ichannel_estimator.hpp"

namespace ofdm {

class LsPilotEstimator final : public IChannelEstimator {
public:
    /// Fewer than two pilots: std::invalid_argument.
    explicit LsPilotEstimator(const FrameLayout& layout);
    /// Wrong buffer sizes: std::invalid_argument.
    void estimate(std::span<const cf64> rxGrid, std::span<cf64> hEst) override;

private:
    int nFft_;
    int nActive_;
    int nSymbols_;
    std::vector<int> pilotBins_;
    CVec pilotSymbols_;
    std::vector<std::size_t> lowerPilot_;
    std::vector<double> t_;
    CVec pilotEstimates_;
};

}  // namespace ofdm
