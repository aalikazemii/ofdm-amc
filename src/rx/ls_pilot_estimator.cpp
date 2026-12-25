// LS pilot estimator implementation. Spec: [EST-1], [EST-2].
#include "ofdm/rx/ls_pilot_estimator.hpp"

#include <cstddef>
#include <span>
#include <stdexcept>

namespace ofdm {

LsPilotEstimator::LsPilotEstimator(const FrameLayout& layout)
    : nFft_(layout.nFft()),
      nActive_(layout.nActive()),
      nSymbols_(layout.nSymbols()),
      pilotSymbols_(layout.pilotSymbols()) {
    const auto& pilotPositions = layout.pilotPositions();
    const auto& activeBins = layout.activeBins();
    const auto& logicalIndex = layout.logicalIndex();
    const auto nPilots = pilotPositions.size();
    if (nPilots < 2) {
        throw std::invalid_argument("LsPilotEstimator requires at least two pilots");
    }
    if (pilotSymbols_.size() != nPilots) {
        throw std::invalid_argument("LsPilotEstimator: pilot symbols do not match pilot positions");
    }

    pilotBins_.reserve(nPilots);
    for (const int position : pilotPositions) {
        if (position < 0 || position >= nActive_) {
            throw std::invalid_argument("LsPilotEstimator: pilot position out of range");
        }
        pilotBins_.push_back(activeBins[static_cast<std::size_t>(position)]);
    }

    lowerPilot_.resize(static_cast<std::size_t>(nActive_));
    t_.resize(static_cast<std::size_t>(nActive_));
    for (int a = 0; a < nActive_; ++a) {
        std::size_t j = 0;
        while (j + 1 < nPilots - 1 &&
               a >= pilotPositions[static_cast<std::size_t>(j + 1)]) {
            ++j;
        }
        const int lA = logicalIndex[static_cast<std::size_t>(a)];
        const int l0 = logicalIndex[static_cast<std::size_t>(pilotPositions[j])];
        const int l1 = logicalIndex[static_cast<std::size_t>(pilotPositions[j + 1])];
        lowerPilot_[static_cast<std::size_t>(a)] = j;
        t_[static_cast<std::size_t>(a)] =
            static_cast<double>(lA - l0) / static_cast<double>(l1 - l0);
    }
    pilotEstimates_.assign(nPilots, cf64{0.0, 0.0});
}

void LsPilotEstimator::estimate(std::span<const cf64> rxGrid, std::span<cf64> hEst) {
    const auto nFft = static_cast<std::size_t>(nFft_);
    const auto nActive = static_cast<std::size_t>(nActive_);
    const auto nSymbols = static_cast<std::size_t>(nSymbols_);
    if (rxGrid.size() != nSymbols * nFft || hEst.size() != nSymbols * nActive) {
        throw std::invalid_argument("LsPilotEstimator::estimate: wrong buffer size");
    }

    const std::size_t nPilots = pilotBins_.size();
    for (std::size_t m = 0; m < nSymbols; ++m) {
        const cf64* row = rxGrid.data() + m * nFft;
        for (std::size_t j = 0; j < nPilots; ++j) {
            pilotEstimates_[j] =
                row[static_cast<std::size_t>(pilotBins_[j])] / pilotSymbols_[j];
        }
        cf64* out = hEst.data() + m * nActive;
        for (std::size_t a = 0; a < nActive; ++a) {
            const std::size_t j = lowerPilot_[a];
            out[a] = pilotEstimates_[j] +
                     t_[a] * (pilotEstimates_[j + 1] - pilotEstimates_[j]);
        }
    }
}

}  // namespace ofdm
