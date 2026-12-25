// Print activity 3.2 LS-estimation values and statistics for comparison with Python.
#include <algorithm>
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
#include "ofdm/core/conventions.hpp"
#include "ofdm/core/rng.hpp"
#include "ofdm/core/types.hpp"
#include "ofdm/phy/bit_source.hpp"
#include "ofdm/phy/frame_layout.hpp"
#include "ofdm/phy/ofdm_demodulator.hpp"
#include "ofdm/phy/ofdm_modulator.hpp"
#include "ofdm/phy/qam_modulator.hpp"
#include "ofdm/rx/ls_pilot_estimator.hpp"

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
        const OfdmParams params = paramsFromCase(entry);
        const FrameLayout layout(params);
        Rng rng(entry.at("seed").get<std::uint64_t>(), entry.at("stream").get<std::uint64_t>());
        TdlChannel channel(profileFromName(entry.at("profile").get<std::string>()),
                           entry.at("rho").get<double>());
        const auto modulation = static_cast<Modulation>(entry.at("modulation").get<int>());
        QamModulator modulator(modulation);
        OfdmModulator ofdmTx(layout);
        OfdmDemodulator ofdmRx(layout);
        PacketParams packet;
        packet.payloadBitsPerPacket = entry.at("payload_bits").get<int>();
        BitSource source(packet);
        LsPilotEstimator estimator(layout);

        const auto nSymbols = static_cast<std::size_t>(layout.nSymbols());
        const auto nFft = static_cast<std::size_t>(layout.nFft());
        const auto nActive = static_cast<std::size_t>(layout.nActive());
        const auto dataCount = static_cast<std::size_t>(layout.dataRePerFrame());
        const auto timeCount = static_cast<std::size_t>(layout.samplesPerFrame());
        const auto bitsPerSym = static_cast<std::size_t>(bitsPerSymbol(modulation));
        const double noiseVariance =
            conv::noiseVarianceFromSnrDb(entry.at("snr_db").get<double>());
        const int frameCount = entry.at("frame_count").get<int>();

        Bits txBits(dataCount * bitsPerSym);
        std::vector<cf64> dataSymbols(dataCount);
        std::vector<cf64> txGrid(nSymbols * nFft);
        std::vector<cf64> txTime(timeCount);
        std::vector<cf64> rxTime(timeCount);
        std::vector<cf64> rxGrid(nSymbols * nFft);
        std::vector<cf64> hEst(nSymbols * nActive);
        for (int frame = 0; frame < frameCount; ++frame) {
            channel.advanceFrame(rng);
            source.fillFrame(rng, txBits);
            modulator.map(txBits, dataSymbols);
            ofdmTx.buildGrid(dataSymbols, txGrid);
            ofdmTx.modulate(txGrid, txTime);
            channel.apply(txTime, rxTime);
            rng.addCawgn(rxTime, noiseVariance);
            ofdmRx.demodulate(rxTime, rxGrid);
            estimator.estimate(rxGrid, hEst);
            for (std::size_t m = 0; m < nSymbols; ++m) {
                const std::size_t row = m * nActive;
                for (std::size_t a = 0; a < nActive; ++a) {
                    const cf64 value = hEst[row + a];
                    std::printf("ls %s %d %zu %zu %.17g %.17g\n", name.c_str(), frame, m, a,
                                value.real(), value.imag());
                }
            }
        }
    }
}

void dumpStats() {
    const auto seed = static_cast<std::uint64_t>(20261226);

    OfdmParams defaults;
    defaults.nSymbolsPerFrame = 2;
    const FrameLayout layout(defaults);
    const auto nSymbols = static_cast<std::size_t>(layout.nSymbols());
    const auto nFft = static_cast<std::size_t>(layout.nFft());
    const auto nActive = static_cast<std::size_t>(layout.nActive());
    constexpr int kFrames = 20000;

    {
        const std::size_t positions[4] = {0, 4, 100, 199};
        const char* names[4] = {"noise_a0", "noise_a4", "noise_a100", "noise_a199"};
        double sums[4] = {0.0, 0.0, 0.0, 0.0};
        Rng rng(seed, 100);
        LsPilotEstimator estimator(layout);
        std::vector<cf64> rxGrid(nSymbols * nFft, cf64{0.0, 0.0});
        std::vector<cf64> hEst(nSymbols * nActive, cf64{0.0, 0.0});
        for (int frame = 0; frame < kFrames; ++frame) {
            std::fill(rxGrid.begin(), rxGrid.end(), cf64{0.0, 0.0});
            rng.addCawgn(rxGrid, 1.0);
            estimator.estimate(rxGrid, hEst);
            for (std::size_t m = 0; m < nSymbols; ++m) {
                for (std::size_t k = 0; k < 4; ++k) {
                    sums[k] += std::norm(hEst[m * nActive + positions[k]]);
                }
            }
        }
        const double count = static_cast<double>(kFrames * static_cast<int>(nSymbols));
        for (std::size_t k = 0; k < 4; ++k) {
            std::printf("stat %s %.17g\n", names[k], sums[k] / count);
        }
    }

    struct MseCase {
        const char* name;
        const char* profile;
        int spacing;
        double snrDb;
        std::uint64_t stream;
    };
    const MseCase cases[] = {
        {"mse_EPA_10dB", "EPA", 8, 10.0, 101},
        {"mse_EPA_30dB", "EPA", 8, 30.0, 102},
        {"mse_EVA_10dB", "EVA", 8, 10.0, 103},
        {"mse_EVA_30dB", "EVA", 8, 30.0, 104},
        {"mse_EVA_spacing4_10dB", "EVA", 4, 10.0, 105},
        {"mse_EVA_spacing4_30dB", "EVA", 4, 30.0, 106},
    };
    for (const MseCase& testCase : cases) {
        OfdmParams params = defaults;
        params.pilotSpacing = testCase.spacing;
        const FrameLayout spacingLayout(params);
        const auto spacingSymbols = static_cast<std::size_t>(spacingLayout.nSymbols());
        const auto spacingFft = static_cast<std::size_t>(spacingLayout.nFft());
        const auto spacingActive = static_cast<std::size_t>(spacingLayout.nActive());
        const auto& spacingActiveBins = spacingLayout.activeBins();
        const auto& spacingPilots = spacingLayout.pilotPositions();
        const auto& spacingPilotSymbols = spacingLayout.pilotSymbols();
        const auto& spacingData = spacingLayout.dataPositions();
        TdlChannel channel(samplePdp3gpp(testCase.profile, 3.84e6), 0.0);
        Rng rng(seed, testCase.stream);
        LsPilotEstimator estimator(spacingLayout);
        const double variance = conv::noiseVarianceFromSnrDb(testCase.snrDb);
        std::vector<cf64> response(spacingFft);
        std::vector<cf64> rxGrid(spacingSymbols * spacingFft);
        std::vector<cf64> hEst(spacingSymbols * spacingActive);
        double differenceSum = 0.0;
        std::size_t sampleCount = 0;
        for (int frame = 0; frame < kFrames; ++frame) {
            channel.advanceFrame(rng);
            channel.frequencyResponse(response);
            std::fill(rxGrid.begin(), rxGrid.end(), cf64{0.0, 0.0});
            for (std::size_t m = 0; m < spacingSymbols; ++m) {
                for (std::size_t j = 0; j < spacingPilots.size(); ++j) {
                    const auto position = static_cast<std::size_t>(spacingPilots[j]);
                    const auto bin = static_cast<std::size_t>(spacingActiveBins[position]);
                    rxGrid[m * spacingFft + bin] = response[bin] * spacingPilotSymbols[j];
                }
            }
            rng.addCawgn(rxGrid, variance);
            estimator.estimate(rxGrid, hEst);
            for (std::size_t m = 0; m < spacingSymbols; ++m) {
                for (const int positionValue : spacingData) {
                    const auto position = static_cast<std::size_t>(positionValue);
                    const auto bin = static_cast<std::size_t>(spacingActiveBins[position]);
                    differenceSum += std::norm(hEst[m * spacingActive + position] - response[bin]);
                    ++sampleCount;
                }
            }
        }
        const double mse = differenceSum / static_cast<double>(sampleCount);
        std::printf("stat %s %.17g\n", testCase.name, mse);
    }
}

}  // namespace

int main(int argc, char** argv) {
    try {
        if (argc == 3 && std::string(argv[1]) == "values") {
            dumpValues(argv[2]);
            return 0;
        }
        if (argc == 2 && std::string(argv[1]) == "stats") {
            dumpStats();
            return 0;
        }
        std::cerr << "usage: dump_3_2 values <ls_estimation.json> | dump_3_2 stats\n";
        return 2;
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << '\n';
        return 2;
    }
}
