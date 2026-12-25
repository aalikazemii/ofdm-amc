// Perfect CSI estimator implementation. Spec: [CH-5].
#include "ofdm/rx/perfect_csi_estimator.hpp"

#include <cstddef>
#include <span>
#include <stdexcept>

namespace ofdm {

PerfectCsiEstimator::PerfectCsiEstimator(const IChannel& channel, const FrameLayout& layout)
    : channel_(channel),
      nFft_(layout.nFft()),
      nActive_(layout.nActive()),
      nSymbols_(layout.nSymbols()),
      activeBins_(layout.activeBins()),
      response_(static_cast<std::size_t>(layout.nFft())) {}

void PerfectCsiEstimator::estimate(std::span<const cf64> rxGrid, std::span<cf64> hEst) {
    const auto nFft = static_cast<std::size_t>(nFft_);
    const auto nActive = static_cast<std::size_t>(nActive_);
    const auto nSymbols = static_cast<std::size_t>(nSymbols_);
    if (rxGrid.size() != nSymbols * nFft || hEst.size() != nSymbols * nActive) {
        throw std::invalid_argument("PerfectCsiEstimator::estimate: wrong buffer size");
    }

    channel_.frequencyResponse(response_);
    for (std::size_t m = 0; m < nSymbols; ++m) {
        const std::size_t row = m * nActive;
        for (std::size_t a = 0; a < nActive; ++a) {
            hEst[row + a] = response_[static_cast<std::size_t>(activeBins_[a])];
        }
    }
}

}  // namespace ofdm
