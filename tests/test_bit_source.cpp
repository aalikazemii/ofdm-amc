// Unit tests for the bit source, packet framing, padding and error counting. Spec: [PKT-1], [PKT-2], [MET-1], C10.
#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <map>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "ofdm/core/config.hpp"
#include "ofdm/core/conventions.hpp"
#include "ofdm/core/rng.hpp"
#include "ofdm/phy/bit_source.hpp"
#include "ofdm/phy/crc16.hpp"

namespace ofdm {
namespace {

using json = nlohmann::json;

std::string sourcePath(const std::string& rel) { return std::string(OFDM_SOURCE_DIR) + "/" + rel; }

Bits filledFrame(const BitSource& source, std::uint64_t seed, std::uint64_t stream, std::size_t frameBits) {
    Bits frame(frameBits);
    Rng rng(seed, stream);
    source.fillFrame(rng, frame);
    return frame;
}

std::string bitString(const Bits& bits) {
    std::string s;
    s.reserve(bits.size());
    for (const std::uint8_t b : bits) s.push_back(b != 0 ? '1' : '0');
    return s;
}

Bits bitsFromString(const std::string& s) {
    Bits bits;
    bits.reserve(s.size());
    for (const char c : s) bits.push_back(static_cast<std::uint8_t>(c == '1' ? 1 : 0));
    return bits;
}

std::uint16_t hex16(const json& j) {
    return static_cast<std::uint16_t>(std::stoul(j.get<std::string>(), nullptr, 16));
}

Modulation modulationFromFrameName(const std::string& name) {
    if (name.find("64qam") != std::string::npos) return Modulation::QAM64;
    if (name.find("16qam") != std::string::npos) return Modulation::QAM16;
    return Modulation::QPSK;
}

TEST(BitSource, PacketsAndPadding) {
    const PacketParams params;
    const BitSource source(params);
    EXPECT_EQ(source.packetBits(), 1040u);

    struct Row {
        std::size_t frameBits;
        std::size_t packets;
        std::size_t padding;
    };
    const Row table[] = {{4900, 4, 740}, {9800, 9, 440}, {14700, 14, 140}};
    for (const Row& row : table) {
        EXPECT_EQ(source.packetsPerFrame(row.frameBits), row.packets);
        EXPECT_EQ(source.paddingBits(row.frameBits), row.padding);
    }

    for (const char* file : {"configs/default.json", "configs/demo.json"}) {
        const ConfigPtr cfg = loadConfig(sourcePath(file));
        const Derived derived = derive(*cfg);
        const BitSource configured(cfg->packet);
        for (const auto& perMod : derived.perMod) {
            const auto frameBits = static_cast<std::size_t>(perMod.bitsPerFrame);
            EXPECT_EQ(configured.packetsPerFrame(frameBits), static_cast<std::size_t>(perMod.packetsPerFrame))
                << file << " " << toString(perMod.m);
            EXPECT_EQ(configured.paddingBits(frameBits), static_cast<std::size_t>(perMod.paddingBits))
                << file << " " << toString(perMod.m);
        }
    }

    EXPECT_EQ(source.packetsPerFrame(1040), 1u);
    EXPECT_EQ(source.paddingBits(1040), 0u);
    EXPECT_EQ(source.packetsPerFrame(1039), 0u);
    EXPECT_EQ(source.paddingBits(1039), 1039u);
}

TEST(BitSource, FrameHasValidCrcs) {
    const BitSource source((PacketParams{}));
    struct Case {
        const char* label;
        Modulation modulation;
        std::size_t frameBits;
    };
    const Case cases[] = {{"QPSK", Modulation::QPSK, 4900}, {"16-QAM", Modulation::QAM16, 9800},
                          {"64-QAM", Modulation::QAM64, 14700}};
    for (const Case& c : cases) {
        const Bits frame = filledFrame(source, 20261215, 30, c.frameBits);
        const std::size_t packets = source.packetsPerFrame(c.frameBits);
        for (std::size_t p = 0; p < packets; ++p) {
            const auto packet = std::span<const std::uint8_t>(frame).subspan(p * source.packetBits(), source.packetBits());
            EXPECT_TRUE(Crc16::check(packet)) << c.label << " packet " << p;
        }
    }
}

TEST(BitSource, PayloadAndPaddingAreTheRawRandomBits) {
    const PacketParams params;
    const BitSource source(params);
    for (const std::size_t frameBits : {4900u, 9800u, 14700u}) {
        const Bits frame = filledFrame(source, 20261215, 31, frameBits);
        Rng rawRng(20261215, 31);
        Bits raw(frameBits);
        rawRng.bits(raw);

        const std::size_t packetLen = source.packetBits();
        const std::size_t payloadLen = static_cast<std::size_t>(params.payloadBitsPerPacket);
        const std::size_t packets = source.packetsPerFrame(frameBits);
        for (std::size_t p = 0; p < packets; ++p) {
            const std::size_t base = p * packetLen;
            for (std::size_t i = 0; i < payloadLen; ++i) {
                ASSERT_EQ(frame[base + i], raw[base + i]) << "frame=" << frameBits << " packet=" << p << " bit=" << i;
            }
        }
        for (std::size_t i = packets * packetLen; i < frameBits; ++i) {
            ASSERT_EQ(frame[i], raw[i]) << "frame=" << frameBits << " padding bit=" << i;
        }
    }
}

TEST(BitSource, RandomStreamPosition) {
    const BitSource source((PacketParams{}));
    const std::size_t frameBits = 4900;
    Bits frame(frameBits);
    Rng rng(20261215, 7);
    source.fillFrame(rng, frame);
    std::array<std::uint8_t, 128> next{};
    rng.bits(next);

    Rng referenceRng(20261215, 7);
    Bits skipped(frameBits);
    referenceRng.bits(skipped);
    std::array<std::uint8_t, 128> expected{};
    referenceRng.bits(expected);

    EXPECT_EQ(next, expected);
}

TEST(BitSource, SameSeedSameFrame) {
    const BitSource source((PacketParams{}));
    const Bits first = filledFrame(source, 20261215, 5, 4900);
    const Bits second = filledFrame(source, 20261215, 5, 4900);
    const Bits otherStream = filledFrame(source, 20261215, 6, 4900);
    EXPECT_EQ(first, second);
    EXPECT_NE(first, otherStream);
}

TEST(BitSource, NoErrors) {
    const BitSource source((PacketParams{}));
    const Bits sent = filledFrame(source, 20261215, 40, 4900);
    const Bits received = sent;
    const FrameResult result = source.countErrors(sent, received, Modulation::QPSK);
    EXPECT_EQ(result.bitErrors, 0);
    EXPECT_EQ(result.bits, 4160);
    EXPECT_EQ(result.packetErrors, 0);
    EXPECT_EQ(result.packets, 4);
    EXPECT_EQ(result.crcFailures, 0);
    EXPECT_EQ(result.goodPayloadBits, 4096);
    EXPECT_EQ(result.modulation, Modulation::QPSK);
}

TEST(BitSource, PaddingErrorsAreIgnored) {
    const BitSource source((PacketParams{}));
    const Bits sent = filledFrame(source, 20261215, 41, 4900);
    Bits received = sent;
    for (const std::size_t pos : {4160u, 4500u, 4899u}) received[pos] ^= 1;
    const FrameResult result = source.countErrors(sent, received, Modulation::QPSK);
    EXPECT_EQ(result.bitErrors, 0);
    EXPECT_EQ(result.bits, 4160);
    EXPECT_EQ(result.packetErrors, 0);
    EXPECT_EQ(result.packets, 4);
    EXPECT_EQ(result.crcFailures, 0);
    EXPECT_EQ(result.goodPayloadBits, 4096);
}

TEST(BitSource, TwoErrorsInOnePacket) {
    const BitSource source((PacketParams{}));
    const Bits sent = filledFrame(source, 20261215, 42, 4900);
    Bits received = sent;
    received[0] ^= 1;
    received[1039] ^= 1;
    const FrameResult result = source.countErrors(sent, received, Modulation::QPSK);
    EXPECT_EQ(result.bitErrors, 2);
    EXPECT_EQ(result.packetErrors, 1);
    EXPECT_EQ(result.goodPayloadBits, 3072);
    EXPECT_EQ(result.bits, 4160);
    EXPECT_EQ(result.packets, 4);
}

TEST(BitSource, PacketBorder) {
    const BitSource source((PacketParams{}));
    const Bits sent = filledFrame(source, 20261215, 43, 4900);
    Bits received = sent;
    received[1039] ^= 1;
    received[1040] ^= 1;
    const FrameResult result = source.countErrors(sent, received, Modulation::QPSK);
    EXPECT_EQ(result.bitErrors, 2);
    EXPECT_EQ(result.packetErrors, 2);
    EXPECT_EQ(result.goodPayloadBits, 2048);
    EXPECT_EQ(result.bits, 4160);
    EXPECT_EQ(result.packets, 4);
}

TEST(BitSource, ErrorInvisibleToCrc) {
    const BitSource source((PacketParams{}));
    const Bits sent = filledFrame(source, 20261215, 44, 4900);
    Bits received = sent;
    for (const std::size_t pos : {100u, 104u, 111u, 116u}) received[pos] ^= 1;
    const FrameResult result = source.countErrors(sent, received, Modulation::QPSK);
    EXPECT_EQ(result.bitErrors, 4);
    EXPECT_EQ(result.packetErrors, 1);
    EXPECT_EQ(result.crcFailures, 0);
    EXPECT_EQ(result.goodPayloadBits, 3072);
    EXPECT_EQ(result.bits, 4160);
    EXPECT_EQ(result.packets, 4);
}

TEST(BitSource, FrameShorterThanOnePacket) {
    const BitSource source((PacketParams{}));
    Bits sent(1039, 0);
    Rng rng(20261215, 45);
    rng.bits(sent);
    Bits received = sent;
    received[0] ^= 1;
    const Bits sentBefore = sent;
    const Bits receivedBefore = received;
    const FrameResult result = source.countErrors(sent, received, Modulation::QAM64);
    EXPECT_EQ(result.bitErrors, 0);
    EXPECT_EQ(result.bits, 0);
    EXPECT_EQ(result.packetErrors, 0);
    EXPECT_EQ(result.packets, 0);
    EXPECT_EQ(result.crcFailures, 0);
    EXPECT_EQ(result.goodPayloadBits, 0);
    EXPECT_EQ(result.modulation, Modulation::QAM64);
    EXPECT_EQ(sent, sentBefore);
    EXPECT_EQ(received, receivedBefore);
}

TEST(BitSource, WrongSizesThrow) {
    const BitSource source((PacketParams{}));
    const Bits sent(4900, 0);
    const Bits received(4899, 0);
    EXPECT_THROW(static_cast<void>(source.countErrors(sent, received, Modulation::QPSK)), std::invalid_argument);

    PacketParams zeroPayload;
    zeroPayload.payloadBitsPerPacket = 0;
    EXPECT_THROW(static_cast<void>(BitSource(zeroPayload)), std::invalid_argument);
    zeroPayload.payloadBitsPerPacket = -8;
    EXPECT_THROW(static_cast<void>(BitSource(zeroPayload)), std::invalid_argument);
}

TEST(BitSource, GoldenData) {
    json j;
    {
        std::ifstream in(sourcePath("tests/golden/crc.json"));
        ASSERT_TRUE(in.good());
        in >> j;
    }

    for (const auto& entry : j.at("crc")) {
        const std::string name = entry.at("name").get<std::string>();
        const Bits bits = bitsFromString(entry.at("bits").get<std::string>());
        EXPECT_EQ(Crc16::compute(bits), hex16(entry.at("crc"))) << name;
    }

    for (const auto& entry : j.at("packets")) {
        PacketParams params;
        params.payloadBitsPerPacket = entry.at("payload_bits").get<int>();
        const BitSource source(params);
        const auto frameBits = static_cast<std::size_t>(entry.at("frame_bits").get<int>());
        EXPECT_EQ(source.packetsPerFrame(frameBits), static_cast<std::size_t>(entry.at("packets").get<int>()))
            << "payload_bits=" << params.payloadBitsPerPacket << " frame_bits=" << frameBits;
        EXPECT_EQ(source.paddingBits(frameBits), static_cast<std::size_t>(entry.at("padding").get<int>()))
            << "payload_bits=" << params.payloadBitsPerPacket << " frame_bits=" << frameBits;
    }

    struct StoredFrame {
        PacketParams packet;
        Bits bits;
    };
    std::map<std::string, StoredFrame> generated;

    for (const auto& entry : j.at("frames")) {
        const std::string name = entry.at("name").get<std::string>();
        PacketParams params;
        params.payloadBitsPerPacket = entry.at("payload_bits").get<int>();
        const auto seed = entry.at("seed").get<std::uint64_t>();
        const auto stream = entry.at("stream").get<std::uint64_t>();
        const auto frameBits = static_cast<std::size_t>(entry.at("frame_bits").get<int>());
        const BitSource source(params);
        Bits frame = filledFrame(source, seed, stream, frameBits);
        const std::string expected = entry.at("tx").get<std::string>();
        ASSERT_EQ(frame.size(), expected.size()) << name;
        EXPECT_EQ(bitString(frame), expected) << name;
        generated.emplace(name, StoredFrame{params, std::move(frame)});
    }

    for (const auto& entry : j.at("counts")) {
        const std::string name = entry.at("name").get<std::string>();
        const std::string frameName = entry.at("frame").get<std::string>();
        const auto it = generated.find(frameName);
        ASSERT_NE(it, generated.end()) << name << " references missing frame " << frameName;
        const StoredFrame& stored = it->second;

        Bits received = stored.bits;
        for (const auto& flip : entry.at("flip")) {
            const int pos = flip.get<int>();
            ASSERT_GE(pos, 0) << name;
            ASSERT_LT(static_cast<std::size_t>(pos), received.size()) << name << " flip position " << pos;
            received[static_cast<std::size_t>(pos)] ^= 1;
        }

        const BitSource source(stored.packet);
        const Modulation modulation = modulationFromFrameName(frameName);
        const FrameResult result = source.countErrors(stored.bits, received, modulation);
        EXPECT_EQ(result.bits, entry.at("bits").get<std::int64_t>()) << name;
        EXPECT_EQ(result.bitErrors, entry.at("bit_errors").get<std::int64_t>()) << name;
        EXPECT_EQ(result.packets, entry.at("packets").get<std::int64_t>()) << name;
        EXPECT_EQ(result.packetErrors, entry.at("packet_errors").get<std::int64_t>()) << name;
        EXPECT_EQ(result.crcFailures, entry.at("crc_failures").get<std::int64_t>()) << name;
        EXPECT_EQ(result.goodPayloadBits, entry.at("good_payload_bits").get<std::int64_t>()) << name;
        EXPECT_EQ(result.modulation, modulation) << name;
    }
}

}  // namespace
}  // namespace ofdm
