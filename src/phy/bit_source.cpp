// Bit source, packets, padding and error counting. Spec: [PKT-1], [PKT-2], [MET-1], C10.
#include "ofdm/phy/bit_source.hpp"

#include <cstddef>
#include <cstdint>
#include <stdexcept>

#include "ofdm/core/conventions.hpp"
#include "ofdm/phy/crc16.hpp"

namespace ofdm {

BitSource::BitSource(const PacketParams& packet) : packet_(packet) {
    if (packet_.payloadBitsPerPacket <= 0) {
        throw std::invalid_argument("BitSource requires a positive payload length");
    }
}

std::size_t BitSource::packetBits() const noexcept { return static_cast<std::size_t>(packet_.packetBits()); }

std::size_t BitSource::packetsPerFrame(std::size_t frameBits) const noexcept { return frameBits / packetBits(); }

std::size_t BitSource::paddingBits(std::size_t frameBits) const noexcept { return frameBits % packetBits(); }

void BitSource::fillFrame(Rng& rng, std::span<std::uint8_t> frame) const {
    rng.bits(frame);
    attachCrc(frame);
}

void BitSource::attachCrc(std::span<std::uint8_t> frame) const {
    const std::size_t packetLen = packetBits();
    const std::size_t payloadLen = static_cast<std::size_t>(packet_.payloadBitsPerPacket);
    const std::size_t packets = packetsPerFrame(frame.size());
    const std::size_t crcLen = static_cast<std::size_t>(conv::kCrcBits);
    for (std::size_t p = 0; p < packets; ++p) {
        const std::size_t base = p * packetLen;
        const std::uint16_t crc = Crc16::compute(frame.subspan(base, payloadLen));
        Crc16::write(crc, frame.subspan(base + payloadLen, crcLen));
    }
}

FrameResult BitSource::countErrors(std::span<const std::uint8_t> sent, std::span<const std::uint8_t> received,
                                   Modulation modulation) const {
    if (sent.size() != received.size()) {
        throw std::invalid_argument("BitSource::countErrors requires equal frame sizes");
    }

    FrameResult result;
    result.modulation = modulation;
    const std::size_t packetLen = packetBits();
    const std::size_t payloadLen = static_cast<std::size_t>(packet_.payloadBitsPerPacket);
    const std::size_t packets = packetsPerFrame(sent.size());
    result.bits = static_cast<std::int64_t>(packets) * static_cast<std::int64_t>(packetLen);
    result.packets = static_cast<std::int64_t>(packets);

    for (std::size_t p = 0; p < packets; ++p) {
        const std::size_t base = p * packetLen;
        bool packetWrong = false;
        for (std::size_t i = 0; i < packetLen; ++i) {
            if (sent[base + i] != received[base + i]) {
                ++result.bitErrors;
                packetWrong = true;
            }
        }
        if (packetWrong) {
            ++result.packetErrors;
        } else {
            result.goodPayloadBits += static_cast<std::int64_t>(payloadLen);
        }
        if (!Crc16::check(received.subspan(base, packetLen))) {
            ++result.crcFailures;
        }
    }
    return result;
}

}  // namespace ofdm
