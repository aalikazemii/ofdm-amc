// Unit tests for PerfectCsiEstimator.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "ofdm/channel/awgn_channel.hpp"
#include "ofdm/channel/pdp.hpp"
#include "ofdm/channel/tdl_channel.hpp"
#include "ofdm/core/config.hpp"
#include "ofdm/core/rng.hpp"
#include "ofdm/core/types.hpp"
#include "ofdm/phy/frame_layout.hpp"
#include "ofdm/phy/ofdm_demodulator.hpp"
#include "ofdm/phy/ofdm_modulator.hpp"
#include "ofdm/rx/perfect_csi_estimator.hpp"

namespace ofdm {
namespace {

using json = nlohmann::json;

std::string sourcePath(const std::string& rel) { return std::string(OFDM_SOURCE_DIR) + "/" + rel; }

OfdmParams defaultOfdm() { return OfdmParams{}; }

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

TEST(PerfectCsi, MatchesTheChannel) {
    const PowerDelayProfile profiles[] = {
        samplePdp3gpp("EPA", 3.84e6),
        samplePdp3gpp("EVA", 3.84e6),
        exponentialPdp(5, 1.5),
    };
    const FrameLayout layout(defaultOfdm());
    const auto nFft = static_cast<std::size_t>(layout.nFft());
    const auto nActive = static_cast<std::size_t>(layout.nActive());
    const auto nSymbols = static_cast<std::size_t>(layout.nSymbols());
    const auto gridCount = nSymbols * nFft;
    const auto estimateCount = nSymbols * nActive;

    for (const PowerDelayProfile& profile : profiles) {
        Rng rng(17, 0);
        TdlChannel channel(profile, 0.9);
        channel.advanceFrame(rng);
        std::vector<cf64> response(nFft);
        channel.frequencyResponse(response);
        PerfectCsiEstimator estimator(channel, layout);
        std::vector<cf64> rxGrid(gridCount, cf64{0.0, 0.0});
        std::vector<cf64> hEst(estimateCount, cf64{0.0, 0.0});
        estimator.estimate(rxGrid, hEst);
        for (std::size_t m = 0; m < nSymbols; ++m) {
            for (std::size_t a = 0; a < nActive; ++a) {
                const auto bin = static_cast<std::size_t>(layout.activeBins()[a]);
                EXPECT_EQ(hEst[m * nActive + a], response[bin]);
            }
        }
    }
}

TEST(PerfectCsi, AwgnIsOne) {
    const FrameLayout layout(defaultOfdm());
    AwgnChannel channel;
    Rng rng(1, 2);
    channel.advanceFrame(rng);
    PerfectCsiEstimator estimator(channel, layout);
    const auto nSymbols = static_cast<std::size_t>(layout.nSymbols());
    const auto nFft = static_cast<std::size_t>(layout.nFft());
    const auto nActive = static_cast<std::size_t>(layout.nActive());
    std::vector<cf64> rxGrid(nSymbols * nFft, cf64{0.0, 0.0});
    std::vector<cf64> hEst(nSymbols * nActive, cf64{0.0, 0.0});
    estimator.estimate(rxGrid, hEst);
    for (const cf64 value : hEst) EXPECT_EQ(value, cf64(1.0, 0.0));
}

TEST(PerfectCsi, AllSymbolsEqualNewValuesInEveryFrame) {
    const FrameLayout layout(defaultOfdm());
    Rng rng(23, 1);
    TdlChannel channel(samplePdp3gpp("EPA", 3.84e6), 0.5);
    PerfectCsiEstimator estimator(channel, layout);
    const auto nSymbols = static_cast<std::size_t>(layout.nSymbols());
    const auto nFft = static_cast<std::size_t>(layout.nFft());
    const auto nActive = static_cast<std::size_t>(layout.nActive());
    std::vector<cf64> rxGrid(nSymbols * nFft, cf64{0.0, 0.0});
    std::vector<cf64> first(nSymbols * nActive, cf64{0.0, 0.0});
    std::vector<cf64> second(nSymbols * nActive, cf64{0.0, 0.0});
    std::vector<cf64> response(nFft);

    channel.advanceFrame(rng);
    estimator.estimate(rxGrid, first);
    for (std::size_t m = 0; m < nSymbols; ++m) {
        for (std::size_t a = 0; a < nActive; ++a) {
            EXPECT_EQ(first[m * nActive + a], first[a]);
        }
    }
    channel.frequencyResponse(response);
    for (std::size_t a = 0; a < nActive; ++a) {
        EXPECT_EQ(first[a], response[static_cast<std::size_t>(layout.activeBins()[a])]);
    }

    channel.advanceFrame(rng);
    estimator.estimate(rxGrid, second);
    channel.frequencyResponse(response);
    for (std::size_t a = 0; a < nActive; ++a) {
        EXPECT_EQ(second[a], response[static_cast<std::size_t>(layout.activeBins()[a])]);
    }
    double maxDifference = 0.0;
    for (std::size_t i = 0; i < first.size(); ++i) {
        maxDifference = std::max(maxDifference, std::abs(first[i] - second[i]));
    }
    EXPECT_GT(maxDifference, 1e-6);
}

TEST(PerfectCsi, ReceivedGridDividedByTheEstimate) {
    const PowerDelayProfile profiles[] = {
        samplePdp3gpp("EPA", 3.84e6),
        samplePdp3gpp("EVA", 3.84e6),
    };
    const FrameLayout layout(defaultOfdm());
    OfdmModulator modulator(layout);
    OfdmDemodulator demodulator(layout);
    const auto nSymbols = static_cast<std::size_t>(layout.nSymbols());
    const auto nFft = static_cast<std::size_t>(layout.nFft());
    const auto nActive = static_cast<std::size_t>(layout.nActive());
    const auto dataCount = static_cast<std::size_t>(layout.dataRePerFrame());
    const auto gridCount = nSymbols * nFft;
    const auto timeCount = static_cast<std::size_t>(layout.samplesPerFrame());
    std::vector<cf64> data(dataCount);
    for (std::size_t i = 0; i < dataCount; ++i) {
        data[i] = cf64{std::sin(0.13 * static_cast<double>(i) + 0.4),
                       std::cos(0.17 * static_cast<double>(i) - 0.2)};
    }

    for (const PowerDelayProfile& profile : profiles) {
        Rng rng(31, 2);
        TdlChannel channel(profile, 0.7);
        channel.advanceFrame(rng);
        std::vector<cf64> txGrid(gridCount);
        std::vector<cf64> txTime(timeCount);
        std::vector<cf64> rxTime(timeCount);
        std::vector<cf64> rxGrid(gridCount);
        std::vector<cf64> hEst(nSymbols * nActive);
        modulator.buildGrid(data, txGrid);
        modulator.modulate(txGrid, txTime);
        channel.apply(txTime, rxTime);
        demodulator.demodulate(rxTime, rxGrid);
        PerfectCsiEstimator estimator(channel, layout);
        estimator.estimate(rxGrid, hEst);
        for (std::size_t m = 0; m < nSymbols; ++m) {
            for (std::size_t a = 0; a < nActive; ++a) {
                const auto bin = static_cast<std::size_t>(layout.activeBins()[a]);
                const cf64 sent = txGrid[m * nFft + bin];
                const cf64 received = rxGrid[m * nFft + bin];
                const cf64 estimate = hEst[m * nActive + a];
                EXPECT_LT(std::abs(received / estimate - sent), 1e-10);
            }
        }
    }
}

TEST(PerfectCsi, WrongSizesThrow) {
    const FrameLayout layout(defaultOfdm());
    AwgnChannel channel;
    PerfectCsiEstimator estimator(channel, layout);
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
}

TEST(PerfectCsi, GoldenData) {
    json golden;
    {
        std::ifstream in(sourcePath("tests/golden/perfect_csi.json"));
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
        PerfectCsiEstimator estimator(channel, layout);
        const auto nSymbols = static_cast<std::size_t>(layout.nSymbols());
        const auto nFft = static_cast<std::size_t>(layout.nFft());
        const auto nActive = static_cast<std::size_t>(layout.nActive());
        std::vector<cf64> rxGrid(nSymbols * nFft, cf64{0.0, 0.0});
        std::vector<cf64> hEst(nSymbols * nActive, cf64{0.0, 0.0});
        const auto frames = entry.at("estimate");
        ASSERT_EQ(frames.size(), entry.at("frame_count").get<std::size_t>()) << name;
        for (std::size_t frame = 0; frame < frames.size(); ++frame) {
            channel.advanceFrame(rng);
            estimator.estimate(rxGrid, hEst);
            const auto& expected = frames.at(frame);
            ASSERT_EQ(expected.size(), nActive) << name << " frame " << frame;
            for (std::size_t a = 0; a < nActive; ++a) {
                const cf64 want{expected.at(a).at(0).get<double>(),
                                expected.at(a).at(1).get<double>()};
                const double scale = std::max(1.0, std::abs(want));
                EXPECT_LE(std::abs(hEst[a] - want) / scale, 1e-9)
                    << name << " frame " << frame << " position " << a;
                EXPECT_LE(std::abs(hEst[(nSymbols - 1) * nActive + a] - want) / scale, 1e-9)
                    << name << " frame " << frame << " last row position " << a;
            }
        }
    }
}

}  // namespace
}  // namespace ofdm
