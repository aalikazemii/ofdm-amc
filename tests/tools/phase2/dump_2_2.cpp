// Print activity 2.2 results from the input fields of tests/golden/qam.json for comparison with Python.
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "ofdm/core/config.hpp"
#include "ofdm/core/rng.hpp"
#include "ofdm/core/types.hpp"
#include "ofdm/phy/bit_source.hpp"
#include "ofdm/phy/qam_modulator.hpp"

namespace {

using namespace ofdm;
using json = nlohmann::json;

void printNumber(double value) { std::printf("%.17g", value); }

Bits bitsFromString(const std::string& text) {
    Bits bits;
    bits.reserve(text.size());
    for (const char c : text) {
        if (c != '0' && c != '1') throw std::runtime_error("invalid bit character in input");
        bits.push_back(static_cast<std::uint8_t>(c == '1' ? 1 : 0));
    }
    return bits;
}

}  // namespace

int main(int argc, char** argv) {
    try {
        if (argc != 2) {
            std::fprintf(stderr, "usage: dump_2_2 <golden.json>\n");
            return 2;
        }
        std::ifstream in(argv[1]);
        if (!in) {
            std::fprintf(stderr, "cannot open input file '%s'\n", argv[1]);
            return 2;
        }
        json input;
        in >> input;

        std::vector<std::pair<int, double>> energies;
        for (const auto& entry : input.at("constellations")) {
            const int modValue = entry.at("modulation").get<int>();
            const QamModulator qam(static_cast<Modulation>(modValue));
            const auto k = static_cast<std::size_t>(qam.bitsPerSymbol());
            const auto& points = entry.at("points");
            if (points.empty()) throw std::runtime_error("constellation has no points");

            double energySum = 0.0;
            for (const auto& point : points) {
                const std::string bitsString = point.at("bits").get<std::string>();
                const Bits bits = bitsFromString(bitsString);
                if (bits.size() != k) {
                    throw std::runtime_error("constellation point has wrong bit count");
                }
                std::vector<cf64> syms(1);
                qam.map(bits, syms);
                std::printf("point %d %s ", modValue, bitsString.c_str());
                printNumber(syms[0].real());
                std::printf(" ");
                printNumber(syms[0].imag());
                std::printf("\n");
                energySum += std::norm(syms[0]);
            }
            energies.emplace_back(modValue, energySum / static_cast<double>(points.size()));
        }

        for (const auto& energy : energies) {
            std::printf("energy %d ", energy.first);
            printNumber(energy.second);
            std::printf("\n");
        }

        for (const auto& entry : input.at("frames")) {
            const std::string name = entry.at("name").get<std::string>();
            const int modValue = entry.at("modulation").get<int>();
            const auto seed = entry.at("seed").get<std::uint64_t>();
            const auto stream = entry.at("stream").get<std::uint64_t>();
            const int payloadBits = entry.at("payload_bits").get<int>();
            const int frameBitsInt = entry.at("frame_bits").get<int>();
            if (payloadBits <= 0 || frameBitsInt < 0) {
                throw std::runtime_error("invalid frame parameters in input");
            }

            PacketParams packet;
            packet.payloadBitsPerPacket = payloadBits;
            const BitSource source(packet);
            const auto frameBits = static_cast<std::size_t>(frameBitsInt);
            Bits frame(frameBits, 0);
            Rng rng(seed, stream);
            source.fillFrame(rng, frame);

            const QamModulator qam(static_cast<Modulation>(modValue));
            const auto k = static_cast<std::size_t>(qam.bitsPerSymbol());
            if (frame.size() % k != 0) {
                throw std::runtime_error("frame bit count is not a multiple of the modulation order");
            }
            std::vector<cf64> syms(frame.size() / k);
            qam.map(frame, syms);
            for (std::size_t i = 0; i < syms.size(); ++i) {
                std::printf("symbol %s %zu ", name.c_str(), i);
                printNumber(syms[i].real());
                std::printf(" ");
                printNumber(syms[i].imag());
                std::printf("\n");
            }
        }

        for (const auto& entry : input.at("decisions")) {
            const std::string name = entry.at("name").get<std::string>();
            const int modValue = entry.at("modulation").get<int>();
            const auto& symbols = entry.at("symbols");
            std::vector<cf64> syms;
            syms.reserve(symbols.size());
            for (const auto& pair : symbols) {
                if (pair.size() != 2u) throw std::runtime_error("decision symbol must have two parts");
                syms.emplace_back(pair.at(0).get<double>(), pair.at(1).get<double>());
            }

            const QamModulator qam(static_cast<Modulation>(modValue));
            const auto k = static_cast<std::size_t>(qam.bitsPerSymbol());
            Bits decided(syms.size() * k, 0);
            qam.demapHard(syms, decided);
            for (std::size_t i = 0; i < syms.size(); ++i) {
                std::printf("decision %s %zu ", name.c_str(), i);
                for (std::size_t b = 0; b < k; ++b) {
                    std::printf("%c", decided[i * k + b] != 0 ? '1' : '0');
                }
                std::printf("\n");
            }
        }
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 2;
    }
}
