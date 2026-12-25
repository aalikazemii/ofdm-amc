// Unit tests for LsPilotEstimator.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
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

namespace ofdm {
namespace {

using json = nlohmann::json;

std::string sourcePath(const std::string& rel) { return std::string(OFDM_SOURCE_DIR) + "/" + rel; }

PowerDelayProfile profileFromName(const std::string& name) {
    if (name == "EXP") return exponentialPdp(5, 1.5);
    return samplePdp3gpp(name, 3.84e6);
}

OfdmParams paramsFromCase(const json& entry) {
    OfdmParams p;
    p.nFft = entry.at("n_fft").get<int>();
    p.nActiveSubcarriers = entry.at("n_active").get<int>();
    p.nCp = entry.at("n_cp").get<int>();
    p.nSymbolsPerFrame = entry.at("n_symbols").get<int>();
    p.pilotSpacing = entry.at("pilot_spacing").get<int>();
    return p;
}

std::size_t pilotIndexAt(const FrameLayout& layout, int position) {
    const auto& pilots = layout.pilotPositions();
    for (std::size_t j = 0; j < pilots.size(); ++j) {
        if (pilots[j] == position) return j;
    }
    throw std::runtime_error("pilot position not found");
}

TEST(LsPilotEstimator, StraightLineIsExact) {
    const FrameLayout layout(OfdmParams{});
    const auto nSymbols = static_cast<std::size_t>(layout.nSymbols());
    const auto nFft = static_cast<std::size_t>(layout.nFft());
    const auto nActive = static_cast<std::size_t>(layout.nActive());
    const auto& activeBins = layout.activeBins();
    const auto& logical = layout.logicalIndex();
    const auto& pilotPositions = layout.pilotPositions();
    const auto& pilotSymbols = layout.pilotSymbols();
    const cf64 intercept{0.7, 0.2};
    const cf64 slope{0.03, -0.01};
    std::vector<cf64> rxGrid(nSymbols * nFft, cf64{0.0, 0.0});
    for (std::size_t m = 0; m < nSymbols; ++m) {
        for (std::size_t j = 0; j < pilotPositions.size(); ++j) {
            const auto position = static_cast<std::size_t>(pilotPositions[j]);
            const auto bin = static_cast<std::size_t>(activeBins[position]);
            const double l = static_cast<double>(logical[position]);
            rxGrid[m * nFft + bin] = pilotSymbols[j] * (intercept + slope * l);
        }
    }
    LsPilotEstimator estimator(layout);
    std::vector<cf64> hEst(nSymbols * nActive, cf64{0.0, 0.0});
    estimator.estimate(rxGrid, hEst);
    for (std::size_t m = 0; m < nSymbols; ++m) {
        for (std::size_t a = 0; a < nActive; ++a) {
            const double l = static_cast<double>(logical[a]);
            const cf64 want = intercept + slope * l;
            EXPECT_LT(std::abs(hEst[m * nActive + a] - want), 1e-12)
                << "symbol " << m << " position " << a;
        }
    }
}

TEST(LsPilotEstimator, ConstantChannelIsExact) {
    const FrameLayout layout(OfdmParams{});
    const auto nSymbols = static_cast<std::size_t>(layout.nSymbols());
    const auto nFft = static_cast<std::size_t>(layout.nFft());
    const auto nActive = static_cast<std::size_t>(layout.nActive());
    const auto& activeBins = layout.activeBins();
    const auto& pilotPositions = layout.pilotPositions();
    const auto& pilotSymbols = layout.pilotSymbols();
    const cf64 channel{1.3, -0.4};
    std::vector<cf64> rxGrid(nSymbols * nFft, cf64{0.0, 0.0});
    for (std::size_t m = 0; m < nSymbols; ++m) {
        for (std::size_t j = 0; j < pilotPositions.size(); ++j) {
            const auto bin = static_cast<std::size_t>(activeBins[static_cast<std::size_t>(pilotPositions[j])]);
            rxGrid[m * nFft + bin] = pilotSymbols[j] * channel;
        }
    }
    LsPilotEstimator estimator(layout);
    std::vector<cf64> hEst(nSymbols * nActive, cf64{0.0, 0.0});
    estimator.estimate(rxGrid, hEst);
    for (const cf64 value : hEst) EXPECT_LT(std::abs(value - channel), 1e-12);
}

TEST(LsPilotEstimator, ExampleNextToDc) {
    const FrameLayout layout(OfdmParams{});
    const auto nSymbols = static_cast<std::size_t>(layout.nSymbols());
    const auto nFft = static_cast<std::size_t>(layout.nFft());
    const auto nActive = static_cast<std::size_t>(layout.nActive());
    const auto& activeBins = layout.activeBins();
    const auto& pilotSymbols = layout.pilotSymbols();
    const std::size_t j96 = pilotIndexAt(layout, 96);
    const std::size_t j104 = pilotIndexAt(layout, 104);
    const cf64 h96{1.0, 0.0};
    const cf64 h104{1.0, 0.9};
    std::vector<cf64> rxGrid(nSymbols * nFft, cf64{0.0, 0.0});
    for (std::size_t m = 0; m < nSymbols; ++m) {
        rxGrid[m * nFft + static_cast<std::size_t>(activeBins[96])] = pilotSymbols[j96] * h96;
        rxGrid[m * nFft + static_cast<std::size_t>(activeBins[104])] = pilotSymbols[j104] * h104;
    }
    LsPilotEstimator estimator(layout);
    std::vector<cf64> hEst(nSymbols * nActive, cf64{0.0, 0.0});
    estimator.estimate(rxGrid, hEst);
    const cf64 want{1.0, 0.5};
    for (std::size_t m = 0; m < nSymbols; ++m) {
        EXPECT_LT(std::abs(hEst[m * nActive + 100] - want), 1e-14);
    }
}

TEST(LsPilotEstimator, ExactAtThePilots) {
    const FrameLayout layout(OfdmParams{});
    const auto nSymbols = static_cast<std::size_t>(layout.nSymbols());
    const auto nFft = static_cast<std::size_t>(layout.nFft());
    const auto nActive = static_cast<std::size_t>(layout.nActive());
    const auto dataCount = static_cast<std::size_t>(layout.dataRePerFrame());
    const auto timeCount = static_cast<std::size_t>(layout.samplesPerFrame());
    const auto& activeBins = layout.activeBins();
    const auto& pilotPositions = layout.pilotPositions();
    Rng rng(41, 3);
    TdlChannel channel(samplePdp3gpp("EVA", 3.84e6), 0.7);
    channel.advanceFrame(rng);
    OfdmModulator modulator(layout);
    OfdmDemodulator demodulator(layout);
    std::vector<cf64> data(dataCount);
    for (std::size_t i = 0; i < dataCount; ++i) {
        data[i] = cf64{std::sin(0.1 * static_cast<double>(i)), std::cos(0.2 * static_cast<double>(i))};
    }
    std::vector<cf64> txGrid(nSymbols * nFft);
    std::vector<cf64> txTime(timeCount);
    std::vector<cf64> rxTime(timeCount);
    std::vector<cf64> rxGrid(nSymbols * nFft);
    modulator.buildGrid(data, txGrid);
    modulator.modulate(txGrid, txTime);
    channel.apply(txTime, rxTime);
    demodulator.demodulate(rxTime, rxGrid);
    std::vector<cf64> response(nFft);
    channel.frequencyResponse(response);
    LsPilotEstimator estimator(layout);
    std::vector<cf64> hEst(nSymbols * nActive);
    estimator.estimate(rxGrid, hEst);
    for (std::size_t m = 0; m < nSymbols; ++m) {
        for (const int positionValue : pilotPositions) {
            const auto position = static_cast<std::size_t>(positionValue);
            const auto bin = static_cast<std::size_t>(activeBins[position]);
            EXPECT_LT(std::abs(hEst[m * nActive + position] - response[bin]), 1e-10);
        }
    }
}

TEST(LsPilotEstimator, SymbolsAreIndependent) {
    const FrameLayout layout(OfdmParams{});
    const auto nSymbols = static_cast<std::size_t>(layout.nSymbols());
    const auto nFft = static_cast<std::size_t>(layout.nFft());
    const auto nActive = static_cast<std::size_t>(layout.nActive());
    const auto& activeBins = layout.activeBins();
    const auto& pilotPositions = layout.pilotPositions();
    const auto& pilotSymbols = layout.pilotSymbols();
    const cf64 h1{2.0, 3.0};
    const cf64 h2{-1.0, 4.0};
    std::vector<cf64> firstGrid(nSymbols * nFft, cf64{0.0, 0.0});
    std::vector<cf64> secondGrid(nSymbols * nFft, cf64{0.0, 0.0});
    for (std::size_t m = 0; m < nSymbols; ++m) {
        for (std::size_t j = 0; j < pilotPositions.size(); ++j) {
            const auto bin = static_cast<std::size_t>(
                activeBins[static_cast<std::size_t>(pilotPositions[j])]);
            const cf64 value = pilotSymbols[j] * (m == 3 ? h2 : h1);
            firstGrid[m * nFft + bin] = pilotSymbols[j] * h1;
            secondGrid[m * nFft + bin] = value;
        }
    }
    LsPilotEstimator estimator(layout);
    std::vector<cf64> first(nSymbols * nActive, cf64{0.0, 0.0});
    std::vector<cf64> second(nSymbols * nActive, cf64{0.0, 0.0});
    estimator.estimate(firstGrid, first);
    estimator.estimate(secondGrid, second);
    for (std::size_t m = 0; m < nSymbols; ++m) {
        for (std::size_t a = 0; a < nActive; ++a) {
            if (m == 3) {
                EXPECT_NE(first[m * nActive + a], second[m * nActive + a]);
            } else {
                EXPECT_EQ(first[m * nActive + a], second[m * nActive + a]);
            }
        }
    }
    EXPECT_LT(std::abs(second[3 * nActive] - h2), 1e-14);
    EXPECT_LT(std::abs(first[3 * nActive] - h1), 1e-14);
}

TEST(LsPilotEstimator, DataValuesHaveNoInfluence) {
    const FrameLayout layout(OfdmParams{});
    const auto nSymbols = static_cast<std::size_t>(layout.nSymbols());
    const auto nFft = static_cast<std::size_t>(layout.nFft());
    const auto nActive = static_cast<std::size_t>(layout.nActive());
    const auto& activeBins = layout.activeBins();
    const auto& pilotPositions = layout.pilotPositions();
    const auto& pilotSymbols = layout.pilotSymbols();
    const auto& dataPositions = layout.dataPositions();
    const auto& nullBins = layout.nullBins();
    const cf64 channel{0.5, -0.5};
    std::vector<cf64> firstGrid(nSymbols * nFft, cf64{0.0, 0.0});
    std::vector<cf64> secondGrid(nSymbols * nFft, cf64{0.0, 0.0});
    for (std::size_t m = 0; m < nSymbols; ++m) {
        for (std::size_t j = 0; j < pilotPositions.size(); ++j) {
            const auto bin = static_cast<std::size_t>(
                activeBins[static_cast<std::size_t>(pilotPositions[j])]);
            const cf64 value = pilotSymbols[j] * channel;
            firstGrid[m * nFft + bin] = value;
            secondGrid[m * nFft + bin] = value;
        }
        for (const int positionValue : dataPositions) {
            const auto bin = static_cast<std::size_t>(
                activeBins[static_cast<std::size_t>(positionValue)]);
            firstGrid[m * nFft + bin] = cf64{1.0, 2.0};
            secondGrid[m * nFft + bin] = cf64{-3.0, 0.25};
        }
        for (const int binValue : nullBins) {
            const auto bin = static_cast<std::size_t>(binValue);
            firstGrid[m * nFft + bin] = cf64{4.0, -1.0};
            secondGrid[m * nFft + bin] = cf64{0.5, 7.0};
        }
    }
    LsPilotEstimator estimator(layout);
    std::vector<cf64> first(nSymbols * nActive, cf64{0.0, 0.0});
    std::vector<cf64> second(nSymbols * nActive, cf64{0.0, 0.0});
    estimator.estimate(firstGrid, first);
    estimator.estimate(secondGrid, second);
    for (std::size_t i = 0; i < first.size(); ++i) EXPECT_EQ(first[i], second[i]);
}

TEST(LsPilotEstimator, NoiseFactor) {
    const FrameLayout layout(OfdmParams{});
    const auto nSymbols = static_cast<std::size_t>(layout.nSymbols());
    const auto nFft = static_cast<std::size_t>(layout.nFft());
    const auto nActive = static_cast<std::size_t>(layout.nActive());
    const std::size_t positions[3] = {0, 4, 199};
    const double expected[3] = {1.0, 0.5, 4.28125};
    double sums[3] = {0.0, 0.0, 0.0};
    std::size_t samples = 0;
    Rng rng(20261226, 55);
    LsPilotEstimator estimator(layout);
    std::vector<cf64> rxGrid(nSymbols * nFft, cf64{0.0, 0.0});
    std::vector<cf64> hEst(nSymbols * nActive, cf64{0.0, 0.0});
    for (int frame = 0; frame < 2000; ++frame) {
        std::fill(rxGrid.begin(), rxGrid.end(), cf64{0.0, 0.0});
        rng.addCawgn(rxGrid, 1.0);
        estimator.estimate(rxGrid, hEst);
        for (std::size_t m = 0; m < nSymbols; ++m) {
            for (std::size_t k = 0; k < 3; ++k) {
                sums[k] += std::norm(hEst[m * nActive + positions[k]]);
            }
            ++samples;
        }
    }
    for (std::size_t k = 0; k < 3; ++k) {
        const double average = sums[k] / static_cast<double>(samples);
        EXPECT_NEAR(average, expected[k], 0.05 * expected[k]) << "position " << positions[k];
    }
}

TEST(LsPilotEstimator, WrongSizesThrow) {
    const FrameLayout layout(OfdmParams{});
    LsPilotEstimator estimator(layout);
    const auto gridCount = static_cast<std::size_t>(layout.nSymbols()) *
                           static_cast<std::size_t>(layout.nFft());
    const auto estimateCount = static_cast<std::size_t>(layout.nSymbols()) *
                               static_cast<std::size_t>(layout.nActive());
    std::vector<cf64> rxGrid(gridCount, cf64{0.0, 0.0});
    std::vector<cf64> hEst(estimateCount, cf64{0.0, 0.0});
    std::vector<cf64> shortGrid(gridCount - 1, cf64{0.0, 0.0});
    std::vector<cf64> longGrid(gridCount + 1, cf64{0.0, 0.0});
    std::vector<cf64> shortEst(estimateCount - 1, cf64{0.0, 0.0});
    std::vector<cf64> longEst(estimateCount + 1, cf64{0.0, 0.0});
    EXPECT_THROW(estimator.estimate(shortGrid, hEst), std::invalid_argument);
    EXPECT_THROW(estimator.estimate(longGrid, hEst), std::invalid_argument);
    EXPECT_THROW(estimator.estimate(rxGrid, shortEst), std::invalid_argument);
    EXPECT_THROW(estimator.estimate(rxGrid, longEst), std::invalid_argument);

    OfdmParams tooFewPilots;
    tooFewPilots.pilotSpacing = 200;
    const FrameLayout onePilot(tooFewPilots);
    EXPECT_THROW(LsPilotEstimator{onePilot}, std::invalid_argument);
}

TEST(LsPilotEstimator, GoldenData) {
    json golden;
    {
        std::ifstream in(sourcePath("tests/golden/ls_estimation.json"));
        ASSERT_TRUE(in.good());
        in >> golden;
    }
    for (const auto& entry : golden.at("cases")) {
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
        const double snrDb = entry.at("snr_db").get<double>();
        const double noiseVariance = conv::noiseVarianceFromSnrDb(snrDb);
        const auto frames = entry.at("first_symbol");
        const auto& lastFrames = entry.at("last_symbol");
        ASSERT_EQ(frames.size(), entry.at("frame_count").get<std::size_t>()) << name;
        ASSERT_EQ(lastFrames.size(), frames.size()) << name;

        Bits txBits(dataCount * bitsPerSym);
        std::vector<cf64> dataSymbols(dataCount);
        std::vector<cf64> txGrid(nSymbols * nFft);
        std::vector<cf64> txTime(timeCount);
        std::vector<cf64> rxTime(timeCount);
        std::vector<cf64> rxGrid(nSymbols * nFft);
        std::vector<cf64> hEst(nSymbols * nActive);
        for (std::size_t frame = 0; frame < frames.size(); ++frame) {
            channel.advanceFrame(rng);
            source.fillFrame(rng, txBits);
            modulator.map(txBits, dataSymbols);
            ofdmTx.buildGrid(dataSymbols, txGrid);
            ofdmTx.modulate(txGrid, txTime);
            channel.apply(txTime, rxTime);
            rng.addCawgn(rxTime, noiseVariance);
            ofdmRx.demodulate(rxTime, rxGrid);
            estimator.estimate(rxGrid, hEst);
            for (std::size_t a = 0; a < nActive; ++a) {
                const cf64 firstWant{frames.at(frame).at(a).at(0).get<double>(),
                                     frames.at(frame).at(a).at(1).get<double>()};
                const cf64 lastWant{lastFrames.at(frame).at(a).at(0).get<double>(),
                                    lastFrames.at(frame).at(a).at(1).get<double>()};
                const double firstScale = std::max(1.0, std::abs(firstWant));
                const double lastScale = std::max(1.0, std::abs(lastWant));
                EXPECT_LE(std::abs(hEst[a] - firstWant) / firstScale, 1e-9)
                    << name << " frame " << frame << " first symbol position " << a;
                EXPECT_LE(std::abs(hEst[(nSymbols - 1) * nActive + a] - lastWant) / lastScale, 1e-9)
                    << name << " frame " << frame << " last symbol position " << a;
            }
        }
    }
}

}  // namespace
}  // namespace ofdm
