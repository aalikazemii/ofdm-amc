// Print activity 3.3 noise-variance, equaliser and SNR values for comparison with Python.
#include <algorithm>
#include <cmath>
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
#include "ofdm/rx/equalizers.hpp"
#include "ofdm/rx/ls_pilot_estimator.hpp"
#include "ofdm/rx/noise_estimators.hpp"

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
    const double floor = input.at("floor").get<double>();

    const auto& singles = input.at("single_values");
    for (std::size_t i = 0; i < singles.size(); ++i) {
        const auto& entry = singles.at(i);
        const std::string caseName = entry.at("case").get<std::string>();
        const cf64 Y{entry.at("y").at(0).get<double>(), entry.at("y").at(1).get<double>()};
        const cf64 H{entry.at("h").at(0).get<double>(), entry.at("h").at(1).get<double>()};
        const double variance = entry.at("variance").get<double>();
        std::vector<cf64> yVec{Y};
        std::vector<cf64> hVec{H};
        std::vector<cf64> xHat(1);
        std::vector<double> postSnr(1);
        ZfEqualizer zf(floor);
        MmseEqualizer mmse(false, floor);
        MmseEqualizer unbiased(true, floor);

        zf.equalize(yVec, hVec, variance, xHat, postSnr);
        std::printf("%s %zu zf %.17g %.17g\n", caseName.c_str(), i, xHat[0].real(), xHat[0].imag());
        mmse.equalize(yVec, hVec, variance, xHat, postSnr);
        std::printf("%s %zu mmse %.17g %.17g\n", caseName.c_str(), i, xHat[0].real(),
                    xHat[0].imag());
        unbiased.equalize(yVec, hVec, variance, xHat, postSnr);
        std::printf("%s %zu mmse_unbiased %.17g %.17g\n", caseName.c_str(), i, xHat[0].real(),
                    xHat[0].imag());
        std::printf("%ssnr %zu %.17g\n", caseName.c_str(), i, postSnr[0]);
    }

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
        NullBinNoiseEstimator noiseEstimator(layout);
        ZfEqualizer zf(floor);
        MmseEqualizer mmse(false, floor);
        MmseEqualizer unbiased(true, floor);

        const auto nSymbols = static_cast<std::size_t>(layout.nSymbols());
        const auto nFft = static_cast<std::size_t>(layout.nFft());
        const auto nActive = static_cast<std::size_t>(layout.nActive());
        const auto dataCount = static_cast<std::size_t>(layout.dataRePerFrame());
        const auto dataPerSymbol = static_cast<std::size_t>(layout.dataRePerSymbol());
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
        std::vector<cf64> yData(dataCount);
        std::vector<cf64> hData(dataCount);
        std::vector<cf64> xHat(dataCount);
        std::vector<double> postSnr(dataCount);
        const auto& dataPositions = layout.dataPositions();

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
            const double variance = noiseEstimator.estimate(rxGrid);
            std::printf("variance %s %d %.17g\n", name.c_str(), frame, variance);

            if (frame == 0) {
                extractData(layout, rxGrid, yData);
                for (std::size_t m = 0; m < nSymbols; ++m) {
                    for (std::size_t d = 0; d < dataPerSymbol; ++d) {
                        const auto position =
                            static_cast<std::size_t>(dataPositions[d]);
                        hData[m * dataPerSymbol + d] = hEst[m * nActive + position];
                    }
                }
                zf.equalize(yData, hData, variance, xHat, postSnr);
                for (std::size_t i = 0; i < dataCount; ++i) {
                    std::printf("zf %s %zu %.17g %.17g\n", name.c_str(), i, xHat[i].real(),
                                xHat[i].imag());
                }
                mmse.equalize(yData, hData, variance, xHat, postSnr);
                for (std::size_t i = 0; i < dataCount; ++i) {
                    std::printf("mmse %s %zu %.17g %.17g\n", name.c_str(), i, xHat[i].real(),
                                xHat[i].imag());
                }
                unbiased.equalize(yData, hData, variance, xHat, postSnr);
                for (std::size_t i = 0; i < dataCount; ++i) {
                    std::printf("mmse_unbiased %s %zu %.17g %.17g\n", name.c_str(), i,
                                xHat[i].real(), xHat[i].imag());
                }
                for (std::size_t i = 0; i < dataCount; ++i) {
                    std::printf("snr %s %zu %.17g\n", name.c_str(), i, postSnr[i]);
                }
            }
        }
    }
}

void dumpStats() {
    const FrameLayout layout(OfdmParams{});
    const auto nSymbols = static_cast<std::size_t>(layout.nSymbols());
    const auto nFft = static_cast<std::size_t>(layout.nFft());
    std::vector<cf64> grid(nSymbols * nFft, cf64{0.0, 0.0});
    const NullBinNoiseEstimator estimator(layout);
    Rng rng(20261226, 110);
    constexpr int kFrames = 20000;
    double sum = 0.0;
    double sumSquares = 0.0;
    for (int frame = 0; frame < kFrames; ++frame) {
        std::fill(grid.begin(), grid.end(), cf64{0.0, 0.0});
        rng.addCawgn(grid, 0.1);
        const double ratio = estimator.estimate(grid) / 0.1;
        sum += ratio;
        sumSquares += ratio * ratio;
    }
    const double mean = sum / kFrames;
    const double variance = std::max(0.0, sumSquares / kFrames - mean * mean);
    std::printf("stat noise_mean %.17g\n", mean);
    std::printf("stat noise_std %.17g\n", std::sqrt(variance));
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
        std::cerr << "usage: dump_3_3 values <equalizers.json> | dump_3_3 stats\n";
        return 2;
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << '\n';
        return 2;
    }
}
