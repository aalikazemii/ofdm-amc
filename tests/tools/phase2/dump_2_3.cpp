// Print activity 2.3 results from the input fields of tests/golden/ofdm_tx.json for comparison with Python.
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "ofdm/core/config.hpp"
#include "ofdm/core/rng.hpp"
#include "ofdm/core/types.hpp"
#include "ofdm/phy/bit_source.hpp"
#include "ofdm/phy/frame_layout.hpp"
#include "ofdm/phy/ofdm_modulator.hpp"
#include "ofdm/phy/qam_modulator.hpp"

namespace {

using namespace ofdm;
using json = nlohmann::json;

void printNumber(double value) { std::printf("%.17g", value); }

void printComplexLine(const char* kind, const std::string& name, std::size_t index, const cf64& value) {
    std::printf("%s %s %zu ", kind, name.c_str(), index);
    printNumber(value.real());
    std::printf(" ");
    printNumber(value.imag());
    std::printf("\n");
}

OfdmParams paramsFromGolden(const json& entry) {
    OfdmParams p;
    p.nFft = entry.at("n_fft").get<int>();
    p.nActiveSubcarriers = entry.at("n_active").get<int>();
    p.nCp = entry.at("n_cp").get<int>();
    p.nSymbolsPerFrame = entry.at("n_symbols").get<int>();
    p.pilotSpacing = entry.at("pilot_spacing").get<int>();
    return p;
}

}  // namespace

int main(int argc, char** argv) {
    try {
        if (argc != 2) {
            std::fprintf(stderr, "usage: dump_2_3 <golden.json>\n");
            return 2;
        }
        std::ifstream in(argv[1]);
        if (!in) {
            std::fprintf(stderr, "cannot open input file '%s'\n", argv[1]);
            return 2;
        }
        json input;
        in >> input;

        for (const auto& entry : input.at("frames")) {
            const std::string name = entry.at("name").get<std::string>();
            const OfdmParams params = paramsFromGolden(entry);
            FrameLayout layout(params);
            const OfdmModulator mod(layout);

            PacketParams packet;
            packet.payloadBitsPerPacket = entry.at("payload_bits").get<int>();
            const BitSource source(packet);
            const auto seed = entry.at("seed").get<std::uint64_t>();
            const auto stream = entry.at("stream").get<std::uint64_t>();
            const int frameBitsInt = entry.at("frame_bits").get<int>();
            if (frameBitsInt < 0) throw std::runtime_error("negative frame_bits in input");
            Bits bits(static_cast<std::size_t>(frameBitsInt), 0);
            Rng rng(seed, stream);
            source.fillFrame(rng, bits);

            const QamModulator qam(static_cast<Modulation>(entry.at("modulation").get<int>()));
            const auto k = static_cast<std::size_t>(qam.bitsPerSymbol());
            if (bits.size() % k != 0) {
                throw std::runtime_error("frame_bits is not a multiple of the modulation order");
            }
            CVec data(bits.size() / k);
            qam.map(bits, data);

            const auto nFft = static_cast<std::size_t>(layout.nFft());
            const auto nSymbols = static_cast<std::size_t>(layout.nSymbols());
            CVec grid(nSymbols * nFft, cf64{0.0, 0.0});
            mod.buildGrid(data, grid);
            CVec time(static_cast<std::size_t>(layout.samplesPerFrame()), cf64{0.0, 0.0});
            mod.modulate(grid, time);

            for (std::size_t i = 0; i < grid.size(); ++i) {
                printComplexLine("grid", name, i, grid[i]);
            }
            for (std::size_t i = 0; i < time.size(); ++i) {
                printComplexLine("time", name, i, time[i]);
            }

            const auto cp = static_cast<std::size_t>(layout.cpLen());
            const auto samplesPerSymbol = static_cast<std::size_t>(layout.samplesPerSymbol());
            for (std::size_t m = 0; m < nSymbols; ++m) {
                double gridEnergy = 0.0;
                double usefulEnergy = 0.0;
                for (std::size_t bin = 0; bin < nFft; ++bin) {
                    gridEnergy += std::norm(grid[m * nFft + bin]);
                }
                for (std::size_t n = 0; n < nFft; ++n) {
                    usefulEnergy += std::norm(time[m * samplesPerSymbol + cp + n]);
                }
                std::printf("energy %s %zu ", name.c_str(), m);
                printNumber(gridEnergy);
                std::printf(" ");
                printNumber(usefulEnergy);
                std::printf("\n");
            }
        }

        for (const auto& entry : input.at("tones")) {
            const int bin = entry.at("bin").get<int>();
            const OfdmParams params = paramsFromGolden(entry);
            FrameLayout layout(params);
            const OfdmModulator mod(layout);
            const auto nFft = static_cast<std::size_t>(layout.nFft());
            const auto nSymbols = static_cast<std::size_t>(layout.nSymbols());
            if (bin < 0 || static_cast<std::size_t>(bin) >= nFft) {
                throw std::runtime_error("tone bin out of range");
            }

            CVec grid(nSymbols * nFft, cf64{0.0, 0.0});
            grid[static_cast<std::size_t>(bin)] = cf64{1.0, 0.0};
            CVec time(static_cast<std::size_t>(layout.samplesPerFrame()), cf64{0.0, 0.0});
            mod.modulate(grid, time);
            for (std::size_t i = 0; i < time.size(); ++i) {
                std::printf("tone %d %zu ", bin, i);
                printNumber(time[i].real());
                std::printf(" ");
                printNumber(time[i].imag());
                std::printf("\n");
            }
        }
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 2;
    }
}
