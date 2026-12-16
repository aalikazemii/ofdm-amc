// Channel estimation. Spec: [EST-1..3]. Implementation: Phase 3 (WBS 3.1-3.2).
#pragma once
#include <span>

#include "ofdm/core/types.hpp"

namespace ofdm {

class IChannelEstimator {
public:
    virtual ~IChannelEstimator() = default;
    /// rxGrid [nSym][nFft] -> estimate on active positions [nSym][nActive].
    /// LS at pilots + linear interpolation over the frequency index l (NOT the active position).
    virtual void estimate(std::span<const cf64> rxGrid, std::span<cf64> hEst) = 0;
};

}  // namespace ofdm
