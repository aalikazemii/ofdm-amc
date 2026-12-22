// Unit tests for CRC-16/CCITT-FALSE. Spec: C6, C7, [CRC-1], section 5 of activity 2.1.
#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "ofdm/core/conventions.hpp"
#include "ofdm/core/rng.hpp"
#include "ofdm/phy/crc16.hpp"
#include "ofdm/phy/frame_layout.hpp"

namespace ofdm {
namespace {

Bits textBits(std::string_view text) {
    Bits bits;
    bits.reserve(text.size() * 8);
    for (const char c : text) {
        const auto byte = static_cast<std::uint8_t>(c);
        for (int k = 7; k >= 0; --k) {
            bits.push_back(static_cast<std::uint8_t>((byte >> k) & 1u));
        }
    }
    return bits;
}

Bits randomBits(std::size_t n, std::uint64_t stream) {
    Bits bits(n);
    Rng rng(20261215, stream);
    rng.bits(bits);
    return bits;
}

Bits appendCrc(const Bits& payload) {
    Bits packet = payload;
    packet.resize(payload.size() + static_cast<std::size_t>(conv::kCrcBits), 0);
    Crc16::write(Crc16::compute(payload),
                 std::span<std::uint8_t>(packet).subspan(payload.size(), static_cast<std::size_t>(conv::kCrcBits)));
    return packet;
}

TEST(Crc16, CheckValue) {
    const Bits bits = textBits("123456789");
    EXPECT_EQ(Crc16::compute(bits), static_cast<std::uint16_t>(conv::kCrcCheck));
}

TEST(Crc16, KnownValues) {
    const Bits zeros(1024, 0);
    const Bits ones(1024, 1);
    EXPECT_EQ(Crc16::compute(zeros), static_cast<std::uint16_t>(0xF00Au));
    EXPECT_EQ(Crc16::compute(ones), static_cast<std::uint16_t>(0x1DA3u));
    EXPECT_EQ(Crc16::compute(pn9(1024)), static_cast<std::uint16_t>(0x1C02u));
}

TEST(Crc16, EmptyInput) {
    const Bits empty;
    EXPECT_EQ(Crc16::compute(empty), static_cast<std::uint16_t>(0xFFFFu));
}

TEST(Crc16, AppendedCrcGivesZero) {
    const std::size_t lengths[] = {1, 7, 16, 100, 1024};
    std::uint64_t stream = 1;
    for (const std::size_t n : lengths) {
        const Bits payload = randomBits(n, stream++);
        const Bits packet = appendCrc(payload);
        EXPECT_TRUE(Crc16::check(packet)) << "payload bits=" << n;
    }
}

TEST(Crc16, EverySingleErrorIsDetected) {
    const Bits packet = appendCrc(randomBits(1024, 20));
    ASSERT_TRUE(Crc16::check(packet));
    for (std::size_t i = 0; i < packet.size(); ++i) {
        Bits corrupted = packet;
        corrupted[i] ^= 1;
        EXPECT_FALSE(Crc16::check(corrupted)) << "flipped bit " << i;
    }
}

TEST(Crc16, EveryBurstUpTo16BitsIsDetected) {
    const Bits packet = appendCrc(randomBits(1024, 21));
    ASSERT_TRUE(Crc16::check(packet));
    Rng rng(20261215, 22);
    std::array<std::uint8_t, 14> interior{};
    for (std::size_t length = 2; length <= 16; ++length) {
        const std::size_t interiorCount = length - 2;
        for (std::size_t start = 0; start + length <= packet.size(); ++start) {
            Bits corrupted = packet;
            corrupted[start] ^= 1;
            corrupted[start + length - 1] ^= 1;
            if (interiorCount > 0) {
                const auto mask = std::span<std::uint8_t>(interior).first(interiorCount);
                rng.bits(mask);
                for (std::size_t j = 0; j < interiorCount; ++j) {
                    if (mask[j] != 0) corrupted[start + 1 + j] ^= 1;
                }
            }
            EXPECT_FALSE(Crc16::check(corrupted)) << "burst length=" << length << " start=" << start;
        }
    }
}

TEST(Crc16, WriteOrder) {
    Bits out(16, 0);
    Crc16::write(static_cast<std::uint16_t>(0x8001u), out);
    EXPECT_EQ(out[0], 1u);
    for (std::size_t i = 1; i < 15; ++i) EXPECT_EQ(out[i], 0u) << "bit " << i;
    EXPECT_EQ(out[15], 1u);
}

TEST(Crc16, WrongSizeThrows) {
    Bits tooShort(15, 0);
    Bits tooLong(17, 0);
    EXPECT_THROW(Crc16::write(static_cast<std::uint16_t>(0x1234u), tooShort), std::invalid_argument);
    EXPECT_THROW(Crc16::write(static_cast<std::uint16_t>(0x1234u), tooLong), std::invalid_argument);
}

}  // namespace
}  // namespace ofdm
