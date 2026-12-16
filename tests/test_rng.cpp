// Unit tests for the deterministic RNG streams. Spec: section 8, test_rng.cpp.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "ofdm/core/rng.hpp"

namespace ofdm {
namespace {

TEST(Rng, ComplexNoiseStatistics) {
    const std::size_t n = 400000;
    const double variance = 0.25;
    CVec x(n, cf64{0.0, 0.0});
    Rng rng(20261215, 5);
    rng.addCawgn(x, variance);

    double sumNorm = 0.0;
    double sumRe2 = 0.0;
    double sumIm2 = 0.0;
    cf64 sumSq{0.0, 0.0};
    for (const auto& v : x) {
        sumNorm += std::norm(v);
        sumRe2 += v.real() * v.real();
        sumIm2 += v.imag() * v.imag();
        sumSq += v * v;
    }
    const double dn = static_cast<double>(n);
    const double meanNorm = sumNorm / dn;
    const double varRe = sumRe2 / dn;
    const double varIm = sumIm2 / dn;
    const double meanSq = std::abs(sumSq / dn);

    EXPECT_NEAR(meanNorm, variance, 0.01 * variance);
    EXPECT_NEAR(varRe, variance / 2.0, 0.015 * (variance / 2.0));
    EXPECT_NEAR(varIm, variance / 2.0, 0.015 * (variance / 2.0));
    EXPECT_LT(meanSq, 0.0025);
}

Bits drawBits(std::uint64_t seed, std::uint64_t stream, std::size_t n) {
    Bits b(n, 0);
    Rng rng(seed, stream);
    rng.bits(b);
    return b;
}

TEST(Rng, Determinism) {
    const Bits a = drawBits(42, 3, 256);
    const Bits b = drawBits(42, 3, 256);
    EXPECT_EQ(a, b);
}

TEST(Rng, StreamIndependence) {
    const Bits a = drawBits(42, 3, 256);
    const Bits b = drawBits(42, 4, 256);
    EXPECT_NE(a, b);
}

TEST(Rng, NoSeedPointCollision) {
    const Bits a = drawBits(1, 1, 256);
    const Bits b = drawBits(2, 0, 256);
    EXPECT_NE(a, b);
}

}  // namespace
}  // namespace ofdm
