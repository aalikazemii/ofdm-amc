// Unit tests for the unitary PocketFFT engine (DP1). Spec: section 8, test_fft.cpp.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <random>
#include <vector>

#include "ofdm/dsp/pocketfft_engine.hpp"

namespace ofdm {
namespace {

CVec randomSignal(std::size_t n, std::uint64_t seed) {
    std::mt19937_64 eng(seed);
    std::normal_distribution<double> nd(0.0, std::sqrt(0.5));
    CVec x(n);
    for (std::size_t i = 0; i < n; ++i) {
        const double re = nd(eng);
        const double im = nd(eng);
        x[i] = cf64{re, im};
    }
    return x;
}

double maxAbsDiff(const CVec& a, const CVec& b) {
    double m = 0.0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        m = std::max(m, std::abs(a[i] - b[i]));
    }
    return m;
}

double energy(const CVec& x) {
    double e = 0.0;
    for (const auto& v : x) e += std::norm(v);
    return e;
}

class FftSizes : public ::testing::TestWithParam<std::size_t> {};

TEST_P(FftSizes, RoundTrip) {
    const std::size_t n = GetParam();
    const auto fft = makeFftEngine(n);
    ASSERT_EQ(fft->size(), n);
    const CVec x = randomSignal(n, 1234 + n);
    CVec X(n);
    CVec y(n);
    fft->forward(x, X);
    fft->inverse(X, y);
    EXPECT_LT(maxAbsDiff(x, y), 1e-12);
}

TEST_P(FftSizes, Parseval) {
    const std::size_t n = GetParam();
    const auto fft = makeFftEngine(n);
    const CVec x = randomSignal(n, 5678 + n);
    CVec X(n);
    fft->forward(x, X);
    const double ex = energy(x);
    const double eX = energy(X);
    EXPECT_LE(std::abs(eX - ex), 1e-12 * ex);
}

INSTANTIATE_TEST_SUITE_P(Sizes, FftSizes, ::testing::Values(std::size_t{64}, std::size_t{100}, std::size_t{256},
                                                            std::size_t{1024}));

TEST(Fft, ForwardMatchesDefinition) {
    const std::size_t ks[8] = {0, 1, 2, 7, 15, 31, 63, 129};
    for (const std::size_t n : {std::size_t{64}, std::size_t{256}}) {
        const auto fft = makeFftEngine(n);
        const CVec x = randomSignal(n, 99 + n);
        CVec X(n);
        fft->forward(x, X);
        const double scale = 1.0 / std::sqrt(static_cast<double>(n));
        for (const std::size_t k : ks) {
            if (k >= n) continue;
            cf64 ref{0.0, 0.0};
            for (std::size_t idx = 0; idx < n; ++idx) {
                const double angle = -2.0 * std::numbers::pi * static_cast<double>(k * idx) / static_cast<double>(n);
                ref += x[idx] * cf64{std::cos(angle), std::sin(angle)};
            }
            ref *= scale;
            EXPECT_LT(std::abs(X[k] - ref), 1e-10) << "N=" << n << " k=" << k;
        }
    }
}

TEST(Fft, InverseMatchesDefinition) {
    const std::size_t n = 64;
    const auto fft = makeFftEngine(n);
    const CVec X = randomSignal(n, 4242);
    CVec x(n);
    fft->inverse(X, x);
    const double scale = 1.0 / std::sqrt(static_cast<double>(n));
    const std::size_t ks[8] = {0, 1, 2, 7, 15, 31, 48, 63};
    for (const std::size_t k : ks) {
        cf64 ref{0.0, 0.0};
        for (std::size_t idx = 0; idx < n; ++idx) {
            const double angle = 2.0 * std::numbers::pi * static_cast<double>(k * idx) / static_cast<double>(n);
            ref += X[idx] * cf64{std::cos(angle), std::sin(angle)};
        }
        ref *= scale;
        EXPECT_LT(std::abs(x[k] - ref), 1e-10) << "k=" << k;
    }
}

TEST(Fft, InPlaceIsBitIdentical) {
    const std::size_t n = 256;
    const auto fft = makeFftEngine(n);
    const CVec x = randomSignal(n, 17);
    CVec y(n);
    fft->forward(x, y);
    CVec inPlace = x;
    fft->forward(inPlace, inPlace);
    ASSERT_EQ(inPlace.size(), y.size());
    for (std::size_t i = 0; i < n; ++i) {
        EXPECT_EQ(inPlace[i].real(), y[i].real());
        EXPECT_EQ(inPlace[i].imag(), y[i].imag());
    }
}

TEST(Fft, CircularConvolutionTheorem) {
    const std::size_t n = 256;
    const auto fft = makeFftEngine(n);
    const CVec x = randomSignal(n, 31337);
    const CVec h = {cf64{1.0, 0.0}, cf64{0.0, 0.5}, cf64{-0.25, 0.1}};

    // circular convolution y = h (x)
    CVec y(n, cf64{0.0, 0.0});
    for (std::size_t idx = 0; idx < n; ++idx) {
        for (std::size_t l = 0; l < h.size(); ++l) {
            const std::size_t src = (idx + n - l) % n;
            y[idx] += h[l] * x[src];
        }
    }

    CVec X(n);
    CVec Y(n);
    fft->forward(x, X);
    fft->forward(y, Y);

    for (std::size_t k = 0; k < n; ++k) {
        // Plain (non-unitary) DFT of h.
        cf64 H{0.0, 0.0};
        for (std::size_t l = 0; l < h.size(); ++l) {
            const double angle = -2.0 * std::numbers::pi * static_cast<double>(k * l) / static_cast<double>(n);
            H += h[l] * cf64{std::cos(angle), std::sin(angle)};
        }
        // Unitary FFT both ways: Y = H_plain * X.
        const cf64 expected = H * X[k];
        EXPECT_LT(std::abs(Y[k] - expected), 1e-12) << "k=" << k;
    }
}

TEST(Fft, DeltaTransformsToConstant) {
    const std::size_t n = 64;
    const auto fft = makeFftEngine(n);
    CVec delta(n, cf64{0.0, 0.0});
    delta[0] = cf64{1.0, 0.0};
    CVec X(n);
    fft->forward(delta, X);
    const double expected = 1.0 / std::sqrt(static_cast<double>(n));
    for (std::size_t k = 0; k < n; ++k) {
        EXPECT_NEAR(X[k].real(), expected, 1e-15);
        EXPECT_NEAR(X[k].imag(), 0.0, 1e-15);
    }
}

TEST(Fft, BadArguments) {
    EXPECT_THROW(static_cast<void>(makeFftEngine(1)), ConfigError);
    EXPECT_THROW(static_cast<void>(makeFftEngine(64, "nope")), ConfigError);
    const auto fft = makeFftEngine(64);
    CVec in(63, cf64{0.0, 0.0});
    CVec out(64, cf64{0.0, 0.0});
    EXPECT_THROW(fft->forward(in, out), std::invalid_argument);
    CVec in2(64, cf64{0.0, 0.0});
    CVec out2(63, cf64{0.0, 0.0});
    EXPECT_THROW(fft->inverse(in2, out2), std::invalid_argument);
}

}  // namespace
}  // namespace ofdm
