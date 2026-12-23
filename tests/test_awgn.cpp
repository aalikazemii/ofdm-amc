// Unit tests for the AWGN channel. Spec: [CH-4], [CH-5], section 5 of activity 2.5.
#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

#include "ofdm/channel/awgn_channel.hpp"
#include "ofdm/core/rng.hpp"
#include "ofdm/core/types.hpp"

namespace ofdm {
namespace {

TEST(AwgnChannel, OutputEqualsInput) {
    const AwgnChannel channel;
    CVec x(300, cf64{0.0, 0.0});
    Bits bits(x.size() * 2, 0);
    Rng rng(20261215, 400);
    rng.bits(bits);
    for (std::size_t i = 0; i < x.size(); ++i) {
        x[i] = cf64{bits[2 * i] != 0 ? 1.25 : -0.75, bits[2 * i + 1] != 0 ? 0.5 : -2.0};
    }
    CVec y(x.size(), cf64{123.0, -456.0});
    channel.apply(x, y);
    ASSERT_EQ(y.size(), x.size());
    for (std::size_t i = 0; i < x.size(); ++i) EXPECT_EQ(y[i], x[i]) << "index " << i;
}

TEST(AwgnChannel, FrequencyResponseIsOne) {
    const AwgnChannel channel;
    CVec H(256, cf64{-7.0, 9.0});
    channel.frequencyResponse(H);
    const cf64 one{1.0, 0.0};
    for (std::size_t k = 0; k < H.size(); ++k) EXPECT_EQ(H[k], one) << "bin " << k;
}

TEST(AwgnChannel, NoDelay) {
    const AwgnChannel channel;
    EXPECT_EQ(channel.maxDelay(), 0);
}

TEST(AwgnChannel, DrawsNoRandomNumbers) {
    AwgnChannel channel;
    Rng used(20261215, 401);
    Rng unused(20261215, 401);
    channel.advanceFrame(used);
    Bits a(512, 0);
    Bits b(512, 0);
    used.bits(a);
    unused.bits(b);
    EXPECT_EQ(a, b);
}

TEST(AwgnChannel, WrongSizesThrow) {
    const AwgnChannel channel;
    CVec x(8, cf64{1.0, 0.0});
    CVec shortY(7, cf64{0.0, 0.0});
    CVec longY(9, cf64{0.0, 0.0});
    CVec shortX(7, cf64{1.0, 0.0});
    CVec longX(9, cf64{1.0, 0.0});
    CVec goodY(8, cf64{0.0, 0.0});
    EXPECT_THROW(channel.apply(x, shortY), std::invalid_argument);
    EXPECT_THROW(channel.apply(x, longY), std::invalid_argument);
    EXPECT_THROW(channel.apply(shortX, goodY), std::invalid_argument);
    EXPECT_THROW(channel.apply(longX, goodY), std::invalid_argument);
}

}  // namespace
}  // namespace ofdm
