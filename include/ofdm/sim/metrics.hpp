// Metric accumulation. Spec: [MET-1..3].
#pragma once
#include <cstdint>

#include "ofdm/core/types.hpp"

namespace ofdm {

struct FrameResult {
    std::int64_t bitErrors = 0, bits = 0;          // over complete packets (payload + CRC)
    std::int64_t packetErrors = 0, packets = 0;    // genie comparison
    std::int64_t crcFailures = 0;                  // consistency check
    std::int64_t goodPayloadBits = 0;
    Modulation modulation = Modulation::QPSK;
};

struct LinkMetrics {
    std::int64_t frames = 0, bitErrors = 0, bits = 0, packetErrors = 0, packets = 0, goodPayloadBits = 0;
    std::int64_t switches = 0;

    void add(const FrameResult& r) {
        ++frames;
        bitErrors += r.bitErrors;
        bits += r.bits;
        packetErrors += r.packetErrors;
        packets += r.packets;
        goodPayloadBits += r.goodPayloadBits;
    }
    double ber() const { return bits ? static_cast<double>(bitErrors) / static_cast<double>(bits) : 0.0; }
    double per() const { return packets ? static_cast<double>(packetErrors) / static_cast<double>(packets) : 0.0; }
    double goodputBps(double tFrameS) const {
        return frames ? static_cast<double>(goodPayloadBits) / (static_cast<double>(frames) * tFrameS) : 0.0;
    }
    double spectralEfficiency(double tFrameS, double occupiedBwHz) const { return goodputBps(tFrameS) / occupiedBwHz; }
};

}  // namespace ofdm
