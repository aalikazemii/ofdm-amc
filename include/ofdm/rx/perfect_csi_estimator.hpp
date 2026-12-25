// Perfect CSI: the true channel, used as reference. Spec: [CH-5].
#pragma once
#include <span>
#include <vector>

#include "ofdm/channel/ichannel.hpp"
#include "ofdm/core/types.hpp"
#include "ofdm/phy/frame_layout.hpp"
#include "ofdm/rx/ichannel_estimator.hpp"

namespace ofdm {

class PerfectCsiEstimator final : public IChannelEstimator {
public:
    /// The channel must live longer than this object.
    PerfectCsiEstimator(const IChannel& channel, const FrameLayout& layout);
    /// hEst[m * nActive + a] = H[b_a] for every symbol m. The values of rxGrid are not used.
    /// Wrong buffer sizes: std::invalid_argument.
    void estimate(std::span<const cf64> rxGrid, std::span<cf64> hEst) override;

private:
    const IChannel& channel_;
    int nFft_;
    int nActive_;
    int nSymbols_;
    std::vector<int> activeBins_;
    std::vector<cf64> response_;
};

}  // namespace ofdm
