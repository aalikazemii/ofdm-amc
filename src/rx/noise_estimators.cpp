// Noise-variance estimator implementations. Spec: [NV-1].
#include "ofdm/rx/noise_estimators.hpp"

#include <cmath>
#include <cstddef>
#include <span>
#include <stdexcept>

namespace ofdm {

NullBinNoiseEstimator::NullBinNoiseEstimator(const FrameLayout& layout)
    : nFft_(layout.nFft()), nSymbols_(layout.nSymbols()), nullBins_(layout.nullBins()) {
    if (nullBins_.empty()) {
        throw std::invalid_argument("NullBinNoiseEstimator requires at least one null bin");
    }
    if (nSymbols_ <= 0) {
        throw std::invalid_argument("NullBinNoiseEstimator requires at least one OFDM symbol");
    }
}

double NullBinNoiseEstimator::estimate(std::span<const cf64> rxGrid) const {
    const auto nFft = static_cast<std::size_t>(nFft_);
    const auto nSymbols = static_cast<std::size_t>(nSymbols_);
    if (rxGrid.size() != nSymbols * nFft) {
        throw std::invalid_argument("NullBinNoiseEstimator::estimate: wrong grid size");
    }
    double sum = 0.0;
    for (std::size_t m = 0; m < nSymbols; ++m) {
        const std::size_t row = m * nFft;
        for (const int binValue : nullBins_) {
            const auto bin = static_cast<std::size_t>(binValue);
            sum += std::norm(rxGrid[row + bin]);
        }
    }
    return sum / static_cast<double>(nSymbols * nullBins_.size());
}

GenieNoiseVarianceEstimator::GenieNoiseVarianceEstimator(double variance) : variance_(variance) {
    if (!std::isfinite(variance) || variance < 0.0) {
        throw std::invalid_argument("GenieNoiseVarianceEstimator requires a finite non-negative variance");
    }
}

double GenieNoiseVarianceEstimator::estimate(std::span<const cf64> rxGrid) const {
    (void)rxGrid;
    return variance_;
}

}  // namespace ofdm
