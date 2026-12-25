// Print activity 3.1 perfect-CSI estimates for comparison with Python.
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "ofdm/channel/pdp.hpp"
#include "ofdm/channel/tdl_channel.hpp"
#include "ofdm/core/config.hpp"
#include "ofdm/core/rng.hpp"
#include "ofdm/core/types.hpp"
#include "ofdm/phy/frame_layout.hpp"
#include "ofdm/rx/perfect_csi_estimator.hpp"

namespace {

using namespace ofdm;
using json = nlohmann::json;

OfdmParams paramsFromCase(const json& entry) {
    OfdmParams p;
    p.nFft = entry.at("n_fft").get<int>();
    p.nActiveSubcarriers = entry.at("n_active").get<int>();
    p.nCp = entry.at("n_cp").get<int>();
    p.nSymbolsPerFrame = entry.at("n_symbols").get<int>();
    p.pilotSpacing = entry.at("pilot_spacing").get<int>();
    return p;
}

PowerDelayProfile profileFromName(const std::string& name) {
    if (name == "EXP") return exponentialPdp(5, 1.5);
    return samplePdp3gpp(name, 3.84e6);
}

void dumpValues(const std::string& path) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("cannot open input file '" + path + "'");
    json input;
    in >> input;

    for (const auto& entry : input.at("cases")) {
        const std::string name = entry.at("name").get<std::string>();
        const std::string profileName = entry.at("profile").get<std::string>();
        const double rho = entry.at("rho").get<double>();
        const auto seed = entry.at("seed").get<std::uint64_t>();
        const auto stream = entry.at("stream").get<std::uint64_t>();
        const int frameCount = entry.at("frame_count").get<int>();

        const OfdmParams params = paramsFromCase(entry);
        const FrameLayout layout(params);
        TdlChannel channel(profileFromName(profileName), rho);
        PerfectCsiEstimator estimator(channel, layout);
        Rng rng(seed, stream);

        const auto nSymbols = static_cast<std::size_t>(layout.nSymbols());
        const auto nFft = static_cast<std::size_t>(layout.nFft());
        const auto nActive = static_cast<std::size_t>(layout.nActive());
        std::vector<cf64> rxGrid(nSymbols * nFft, cf64{0.0, 0.0});
        std::vector<cf64> hEst(nSymbols * nActive, cf64{0.0, 0.0});

        const int symbols[3] = {0, 7, layout.nSymbols() - 1};
        for (int frame = 0; frame < frameCount; ++frame) {
            channel.advanceFrame(rng);
            estimator.estimate(rxGrid, hEst);
            for (const int symbol : symbols) {
                const auto row = static_cast<std::size_t>(symbol) * nActive;
                for (std::size_t position = 0; position < nActive; ++position) {
                    const cf64 value = hEst[row + position];
                    std::printf("perfect %s %d %d %zu %.17g %.17g\n", name.c_str(), frame, symbol,
                                position, value.real(), value.imag());
                }
            }
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    try {
        if (argc != 3 || std::string(argv[1]) != "values") {
            std::cerr << "usage: dump_3_1 values <perfect_csi.json>\n";
            return 2;
        }
        dumpValues(argv[2]);
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << '\n';
        return 2;
    }
}
