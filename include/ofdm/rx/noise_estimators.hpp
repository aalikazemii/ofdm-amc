// Noise-variance estimators. Spec: [NV-1].
#pragma once
#include <span>
#include <vector>

#include "ofdm/core/types.hpp"
#include "ofdm/phy/frame_layout.hpp"
#include "ofdm/rx/inoise_estimator.hpp"

namespace ofdm {

class NullBinNoiseEstimator final : public INoiseVarianceEstimator {
public:
    /// A layout without null bins raises std::invalid_argument.
    explicit NullBinNoiseEstimator(const FrameLayout& layout);
    /// Wrong grid size raises std::invalid_argument.
    double estimate(std::span<const cf64> rxGrid) const override;

private:
    int nFft_;
    int nSymbols_;
    std::vector<int> nullBins_;
};

class GenieNoiseVarianceEstimator final : public INoiseVarianceEstimator {
public:
    /// A negative or non-finite variance raises std::invalid_argument.
    explicit GenieNoiseVarianceEstimator(double variance);
    double estimate(std::span<const cf64> rxGrid) const override;

private:
    double variance_;
};

}  // namespace ofdm
