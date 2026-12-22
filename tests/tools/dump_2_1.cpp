// Print activity 2.1 results from the input fields of tests/golden/crc.json for comparison with Python.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <map>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "ofdm/core/conventions.hpp"
#include "ofdm/phy/bit_source.hpp"
#include "ofdm/phy/crc16.hpp"

namespace {

using namespace ofdm;
using json = nlohmann::json;

std::string hex16(std::uint16_t value) {
    static constexpr char kDigits[] = "0123456789ABCDEF";
    std::string s(4, '0');
    for (int i = 0; i < 4; ++i) {
        const auto nibble = static_cast<unsigned>((static_cast<unsigned>(value) >> (4 * i)) & 0xFu);
        s[static_cast<std::size_t>(3 - i)] = kDigits[nibble];
    }
    return s;
}

Bits bitsFromString(const std::string& text) {
    Bits bits;
    bits.reserve(text.size());
    for (const char c : text) {
        if (c != '0' && c != '1') throw std::runtime_error("invalid bit character in input");
        bits.push_back(static_cast<std::uint8_t>(c == '1' ? 1 : 0));
    }
    return bits;
}

std::uint16_t crcFromFrame(std::span<const std::uint8_t> frame, std::size_t base, std::size_t payloadLen) {
    std::uint16_t crc = 0;
    for (std::size_t i = 0; i < static_cast<std::size_t>(conv::kCrcBits); ++i) {
        const auto bit = static_cast<std::uint16_t>(frame[base + payloadLen + i] & 1u);
        crc = static_cast<std::uint16_t>((crc << 1) | bit);
    }
    return crc;
}

void writeBits(const Bits& frame, std::size_t first, std::size_t count) {
    for (std::size_t i = 0; i < count; ++i) {
        std::cout << static_cast<char>('0' + (frame[first + i] & 1u));
    }
}

Modulation modulationFromFrameName(const std::string& name) {
    if (name.find("64qam") != std::string::npos) return Modulation::QAM64;
    if (name.find("16qam") != std::string::npos) return Modulation::QAM16;
    return Modulation::QPSK;
}

struct StoredFrame {
    PacketParams packet;
    Bits bits;
};

}  // namespace

int main(int argc, char** argv) {
    try {
        if (argc != 2) {
            std::cerr << "usage: dump_2_1 <golden.json>\n";
            return 2;
        }
        std::ifstream in(argv[1]);
        if (!in) {
            std::cerr << "cannot open input file '" << argv[1] << "'\n";
            return 2;
        }
        json input;
        in >> input;

        for (const auto& entry : input.at("crc")) {
            const std::string name = entry.at("name").get<std::string>();
            const Bits bits = bitsFromString(entry.at("bits").get<std::string>());
            std::cout << "crc " << name << ' ' << bits.size() << ' ' << hex16(Crc16::compute(bits)) << '\n';
        }

        for (const auto& entry : input.at("packets")) {
            PacketParams packet;
            packet.payloadBitsPerPacket = entry.at("payload_bits").get<int>();
            const int frameBits = entry.at("frame_bits").get<int>();
            if (frameBits < 0) throw std::runtime_error("negative frame_bits in packets input");
            const BitSource source(packet);
            const auto frameBitsSize = static_cast<std::size_t>(frameBits);
            std::cout << "packets " << packet.payloadBitsPerPacket << ' ' << frameBits << ' '
                      << source.packetsPerFrame(frameBitsSize) << ' ' << source.paddingBits(frameBitsSize) << '\n';
        }

        std::map<std::string, StoredFrame> generated;
        for (const auto& entry : input.at("frames")) {
            const std::string name = entry.at("name").get<std::string>();
            PacketParams packet;
            packet.payloadBitsPerPacket = entry.at("payload_bits").get<int>();
            const auto seed = entry.at("seed").get<std::uint64_t>();
            const auto stream = entry.at("stream").get<std::uint64_t>();
            const int frameBits = entry.at("frame_bits").get<int>();
            if (frameBits < 0) throw std::runtime_error("negative frame_bits in frames input");
            const auto frameBitsSize = static_cast<std::size_t>(frameBits);
            Bits frame(frameBitsSize, 0);
            const BitSource source(packet);
            Rng rng(seed, stream);
            source.fillFrame(rng, frame);

            const std::size_t packetLen = source.packetBits();
            const std::size_t payloadLen = static_cast<std::size_t>(packet.payloadBitsPerPacket);
            const std::size_t packets = source.packetsPerFrame(frameBitsSize);
            for (std::size_t p = 0; p < packets; ++p) {
                const std::size_t base = p * packetLen;
                std::cout << "frame_crc " << name << ' ' << p << ' ' << hex16(crcFromFrame(frame, base, payloadLen))
                          << '\n';
            }
            for (std::size_t pos = 0; pos < frameBitsSize; pos += 64) {
                const std::size_t count = std::min<std::size_t>(64, frameBitsSize - pos);
                std::cout << "frame_bits " << name << ' ' << pos << ' ';
                writeBits(frame, pos, count);
                std::cout << '\n';
            }
            generated.emplace(name, StoredFrame{packet, std::move(frame)});
        }

        for (const auto& entry : input.at("counts")) {
            const std::string name = entry.at("name").get<std::string>();
            const std::string frameName = entry.at("frame").get<std::string>();
            const auto it = generated.find(frameName);
            if (it == generated.end()) {
                throw std::runtime_error("unknown frame '" + frameName + "' in counts entry '" + name + "'");
            }
            const StoredFrame& stored = it->second;
            Bits received = stored.bits;
            for (const auto& flip : entry.at("flip")) {
                const int pos = flip.get<int>();
                if (pos < 0 || static_cast<std::size_t>(pos) >= received.size()) {
                    throw std::runtime_error("flip position out of range in counts entry '" + name + "'");
                }
                received[static_cast<std::size_t>(pos)] ^= 1;
            }
            const BitSource source(stored.packet);
            const FrameResult result = source.countErrors(stored.bits, received, modulationFromFrameName(frameName));
            std::cout << "count " << name << " bits=" << result.bits << " bit_errors=" << result.bitErrors
                      << " packets=" << result.packets << " packet_errors=" << result.packetErrors
                      << " crc_failures=" << result.crcFailures << " good_payload_bits=" << result.goodPayloadBits
                      << '\n';
        }
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << '\n';
        return 2;
    }
}
