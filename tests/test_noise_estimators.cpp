// Unit tests for the noise-variance estimators.
#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <vector>

#include "ofdm/core/config.hpp"
#include "ofdm/core/rng.hpp"
#include "ofdm/core/types.hpp"
#include "ofdm/phy/frame_layout.hpp"
#include "ofdm/rx/noise_estimators.hpp"

namespace ofdm {
namespace {

TEST(NullBinNoiseEstimator, NullBinsOnly) {
    const FrameLayout layout(OfdmParams{});
    const auto nSymbols = static_cast<std::size_t>(layout.nSymbols());
    const auto nFft = static_cast<std::size_t>(layout.nFft());
    std::vector<cf64> grid(nSymbols * nFft, cf64{100.0, 0.0});
    for (std::size_t m = 0; m < nSymbols; ++m) {
        for (const int binValue : layout.nullBins()) {
            grid[m * nFft + static_cast<std::size_t>(binValue)] = cf64{2.0, 0.0};
        }
    }
    const NullBinNoiseEstimator estimator(layout);
    EXPECT_NEAR(estimator.estimate(grid), 4.0, 1e-15);
}

TEST(NullBinNoiseEstimator, Statistics) {
    const FrameLayout layout(OfdmParams{});
    const auto nSymbols = static_cast<std::size_t>(layout.nSymbols());
    const auto nFft = static_cast<std::size_t>(layout.nFft());
    std::vector<cf64> grid(nSymbols * nFft, cf64{0.0, 0.0});
    const NullBinNoiseEstimator estimator(layout);
    Rng rng(20261226, 90);
    constexpr double kVariance = 0.1;
    constexpr int kFrames = 5000;
    double sumRatio = 0.0;
    double sumSquares = 0.0;
    for (int frame = 0; frame < kFrames; ++frame) {
        std::fill(grid.begin(), grid.end(), cf64{0.0, 0.0});
        rng.addCawgn(grid, kVariance);
        const double ratio = estimator.estimate(grid) / kVariance;
        sumRatio += ratio;
        sumSquares += ratio * ratio;
    }
    const double meanRatio = sumRatio / kFrames;
    const double varianceRatio = std::max(0.0, sumSquares / kFrames - meanRatio * meanRatio);
    const double stdRatio = std::sqrt(varianceRatio);
    EXPECT_NEAR(meanRatio * kVariance, kVariance, 0.01 * kVariance);
    EXPECT_GE(stdRatio, 0.032);
    EXPECT_LE(stdRatio, 0.040);
}

TEST(GenieNoiseVarianceEstimator, Genie) {
    std::vector<cf64> grid(8, cf64{0.0, 0.0});
    const GenieNoiseVarianceEstimator estimator(0.125);
    EXPECT_DOUBLE_EQ(estimator.estimate(grid), 0.125);
    EXPECT_THROW(GenieNoiseVarianceEstimator{-0.1}, std::invalid_argument);
    EXPECT_THROW(GenieNoiseVarianceEstimator{std::numeric_limits<double>::quiet_NaN()},
                 std::invalid_argument);
    EXPECT_THROW(GenieNoiseVarianceEstimator{std::numeric_limits<double>::infinity()},
                 std::invalid_argument);
    EXPECT_THROW(GenieNoiseVarianceEstimator{-std::numeric_limits<double>::infinity()},
                 std::invalid_argument);
}

TEST(NullBinNoiseEstimator, WrongSizesThrow) {
    const FrameLayout layout(OfdmParams{});
    const NullBinNoiseEstimator estimator(layout);
    const auto count = static_cast<std::size_t>(layout.nSymbols()) *
                       static_cast<std::size_t>(layout.nFft());
    std::vector<cf64> good(count, cf64{0.0, 0.0});
    std::vector<cf64> shortGrid(count - 1, cf64{0.0, 0.0});
    std::vector<cf64> longGrid(count + 1, cf64{0.0, 0.0});
    EXPECT_THROW(estimator.estimate(shortGrid), std::invalid_argument);
    EXPECT_THROW(estimator.estimate(longGrid), std::invalid_argument);
    EXPECT_NO_THROW(estimator.estimate(good));
}

}  // namespace
}  // namespace ofdm
