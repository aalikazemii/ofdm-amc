// Unit tests for the OFDM transmitter: resource grid, IFFT and cyclic prefix.
// Spec: [GRID-3], [OFDM-1], [OFDM-2], section 5 of activity 2.3.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <limits>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "ofdm/core/config.hpp"
#include "ofdm/core/rng.hpp"
#include "ofdm/core/types.hpp"
#include "ofdm/dsp/ifft_engine.hpp"
#include "ofdm/dsp/pocketfft_engine.hpp"
#include "ofdm/phy/bit_source.hpp"
#include "ofdm/phy/frame_layout.hpp"
#include "ofdm/phy/ofdm_modulator.hpp"
#include "ofdm/phy/qam_modulator.hpp"

namespace ofdm {
namespace {

using json = nlohmann::json;

std::string sourcePath(const std::string& rel) { return std::string(OFDM_SOURCE_DIR) + "/" + rel; }

CVec qpskData(const FrameLayout& layout, std::uint64_t seed, std::uint64_t stream) {
    const auto dataCount = static_cast<std::size_t>(layout.dataRePerFrame());
    Bits bits(dataCount * 2, 0);
    Rng rng(seed, stream);
    rng.bits(bits);
    const QamModulator qam(Modulation::QPSK);
    CVec data(dataCount);
    qam.map(bits, data);
    return data;
}

double maxComponentError(const CVec& actual, const json& expected, const std::string& label) {
    EXPECT_EQ(expected.size(), actual.size()) << label;
    double maxErr = 0.0;
    const std::size_t count = std::min(expected.size(), actual.size());
    for (std::size_t i = 0; i < count; ++i) {
        const auto& pair = expected.at(i);
        EXPECT_EQ(pair.size(), 2u) << label << " index " << i;
        if (pair.size() != 2u) continue;
        const cf64 want{pair.at(0).get<double>(), pair.at(1).get<double>()};
        maxErr = std::max(maxErr, std::abs(actual[i] - want));
    }
    return maxErr;
}

double maxComponentValue(const json& expected) {
    double maxVal = 0.0;
    for (const auto& pair : expected) {
        maxVal = std::max(maxVal, std::abs(pair.at(0).get<double>()));
        maxVal = std::max(maxVal, std::abs(pair.at(1).get<double>()));
    }
    return maxVal;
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

TEST(OfdmModulator, GridPlacement) {
    OfdmParams demo = loadConfig(sourcePath("configs/demo.json"))->ofdm;
    const OfdmParams cases[] = {OfdmParams{}, demo};
    for (const OfdmParams& params : cases) {
        FrameLayout layout(params);
        const OfdmModulator mod(layout);
        const auto dataCount = static_cast<std::size_t>(layout.dataRePerFrame());
        CVec data(dataCount);
        for (std::size_t i = 0; i < dataCount; ++i) {
            data[i] = cf64{static_cast<double>(i) + 1.0, 0.0};
        }

        const auto gridCount = static_cast<std::size_t>(layout.nSymbols()) *
                               static_cast<std::size_t>(layout.nFft());
        CVec grid(gridCount, cf64{0.0, 0.0});
        mod.buildGrid(data, grid);

        const auto nFft = static_cast<std::size_t>(layout.nFft());
        const auto nSymbols = static_cast<std::size_t>(layout.nSymbols());
        const auto& active = layout.activeBins();
        const auto& dataPos = layout.dataPositions();
        const auto& pilotPos = layout.pilotPositions();
        const CVec& pilots = layout.pilotSymbols();

        std::size_t nextData = 0;
        for (std::size_t m = 0; m < nSymbols; ++m) {
            for (const int a : dataPos) {
                const auto bin = static_cast<std::size_t>(active[static_cast<std::size_t>(a)]);
                EXPECT_EQ(grid[m * nFft + bin], data[nextData]) << "symbol " << m << " position " << a;
                ++nextData;
            }
            for (std::size_t j = 0; j < pilotPos.size(); ++j) {
                const auto bin = static_cast<std::size_t>(active[static_cast<std::size_t>(pilotPos[j])]);
                EXPECT_EQ(grid[m * nFft + bin], pilots[j]) << "symbol " << m << " pilot " << j;
            }
        }
        EXPECT_EQ(nextData, dataCount);
    }
}

TEST(OfdmModulator, NullBinsAreZero) {
    FrameLayout layout{OfdmParams{}};
    const OfdmModulator mod(layout);
    CVec data = qpskData(layout, 20261215, 50);
    const auto gridCount = static_cast<std::size_t>(layout.nSymbols()) *
                           static_cast<std::size_t>(layout.nFft());
    CVec grid(gridCount, cf64{7.0, -3.0});
    mod.buildGrid(data, grid);

    const auto nFft = static_cast<std::size_t>(layout.nFft());
    const cf64 zero{0.0, 0.0};
    EXPECT_EQ(static_cast<int>(layout.nullBins().size()), layout.nFft() - layout.nActive());
    for (int m = 0; m < layout.nSymbols(); ++m) {
        for (const int bin : layout.nullBins()) {
            const auto index = static_cast<std::size_t>(m) * nFft + static_cast<std::size_t>(bin);
            EXPECT_EQ(grid[index], zero) << "symbol " << m << " bin " << bin;
        }
    }
}

TEST(OfdmModulator, OldValuesAreErased) {
    FrameLayout layout{OfdmParams{}};
    const OfdmModulator mod(layout);
    CVec data = qpskData(layout, 20261215, 51);
    const auto gridCount = static_cast<std::size_t>(layout.nSymbols()) *
                           static_cast<std::size_t>(layout.nFft());
    CVec clean(gridCount, cf64{0.0, 0.0});
    CVec dirty(gridCount, cf64{123.0, -456.0});
    mod.buildGrid(data, clean);
    mod.buildGrid(data, dirty);
    for (std::size_t i = 0; i < gridCount; ++i) {
        EXPECT_EQ(dirty[i], clean[i]) << "index " << i;
    }
}

TEST(OfdmModulator, SingleBin) {
    OfdmParams p;
    p.nFft = 256;
    p.nActiveSubcarriers = 200;
    p.nCp = 18;
    p.nSymbolsPerFrame = 1;
    p.pilotSpacing = 8;
    FrameLayout layout(p);
    const OfdmModulator mod(layout);

    CVec grid(256, cf64{0.0, 0.0});
    grid[1] = cf64{1.0, 0.0};
    CVec time(static_cast<std::size_t>(layout.samplesPerFrame()), cf64{0.0, 0.0});
    mod.modulate(grid, time);

    const double pi = std::acos(-1.0);
    const double scale = std::sqrt(256.0);
    const auto cp = static_cast<std::size_t>(layout.cpLen());
    for (std::size_t n = 0; n < 256; ++n) {
        const double angle = 2.0 * pi * 1.0 * static_cast<double>(n) / 256.0;
        const cf64 expected{std::cos(angle) / scale, std::sin(angle) / scale};
        const cf64 actual = time[cp + n];
        EXPECT_NEAR(actual.real(), expected.real(), 1e-15) << "n=" << n;
        EXPECT_NEAR(actual.imag(), expected.imag(), 1e-15) << "n=" << n;
        EXPECT_NEAR(std::abs(actual), 1.0 / 16.0, 1e-15) << "n=" << n;
    }
}

TEST(OfdmModulator, CyclicPrefix) {
    OfdmParams demo = loadConfig(sourcePath("configs/demo.json"))->ofdm;
    const OfdmParams cases[] = {OfdmParams{}, demo};
    for (const OfdmParams& params : cases) {
        FrameLayout layout(params);
        const OfdmModulator mod(layout);
        CVec data = qpskData(layout, 20261215, 52);
        const auto gridCount = static_cast<std::size_t>(layout.nSymbols()) *
                               static_cast<std::size_t>(layout.nFft());
        CVec grid(gridCount, cf64{0.0, 0.0});
        mod.buildGrid(data, grid);
        CVec time(static_cast<std::size_t>(layout.samplesPerFrame()), cf64{0.0, 0.0});
        mod.modulate(grid, time);

        double totalEnergy = 0.0;
        for (const cf64& sample : time) totalEnergy += std::norm(sample);
        EXPECT_GT(totalEnergy, 0.0);

        const auto nFft = static_cast<std::size_t>(layout.nFft());
        const auto cp = static_cast<std::size_t>(layout.cpLen());
        const auto sps = static_cast<std::size_t>(layout.samplesPerSymbol());
        ASSERT_GT(cp, 0u);
        for (std::size_t m = 0; m < static_cast<std::size_t>(layout.nSymbols()); ++m) {
            const std::size_t start = m * sps;
            for (std::size_t i = 0; i < cp; ++i) {
                EXPECT_EQ(time[start + i], time[start + nFft + i])
                    << "symbol " << m << " prefix sample " << i;
            }
        }
    }
}

TEST(OfdmModulator, NoPrefix) {
    OfdmParams p = loadConfig(sourcePath("configs/demo.json"))->ofdm;
    p.nCp = 0;
    p.nSymbolsPerFrame = 3;
    OfdmParams withPrefix = p;
    withPrefix.nCp = 16;

    FrameLayout layout(p);
    FrameLayout prefixLayout(withPrefix);
    const OfdmModulator mod(layout);
    const OfdmModulator prefixMod(prefixLayout);
    CVec data = qpskData(layout, 20261215, 53);
    const auto gridCount = static_cast<std::size_t>(layout.nSymbols()) *
                           static_cast<std::size_t>(layout.nFft());
    CVec grid(gridCount, cf64{0.0, 0.0});
    CVec prefixGrid(gridCount, cf64{0.0, 0.0});
    mod.buildGrid(data, grid);
    prefixMod.buildGrid(data, prefixGrid);

    CVec time(static_cast<std::size_t>(layout.samplesPerFrame()), cf64{0.0, 0.0});
    CVec prefixTime(static_cast<std::size_t>(prefixLayout.samplesPerFrame()), cf64{0.0, 0.0});
    mod.modulate(grid, time);
    prefixMod.modulate(prefixGrid, prefixTime);

    const auto nFft = static_cast<std::size_t>(layout.nFft());
    ASSERT_EQ(time.size(), static_cast<std::size_t>(layout.nSymbols()) * nFft);
    double gridEnergy = 0.0;
    double timeEnergy = 0.0;
    for (const cf64& value : grid) gridEnergy += std::norm(value);
    for (const cf64& value : time) timeEnergy += std::norm(value);
    EXPECT_GT(gridEnergy, 0.0);
    EXPECT_GT(timeEnergy, 0.0);
    double maxErr = 0.0;
    for (std::size_t m = 0; m < static_cast<std::size_t>(layout.nSymbols()); ++m) {
        const std::size_t noPrefixStart = m * nFft;
        const std::size_t prefixUsefulStart =
            m * static_cast<std::size_t>(prefixLayout.samplesPerSymbol()) +
            static_cast<std::size_t>(prefixLayout.cpLen());
        for (std::size_t n = 0; n < nFft; ++n) {
            maxErr = std::max(maxErr, std::abs(time[noPrefixStart + n] - prefixTime[prefixUsefulStart + n]));
        }
    }
    EXPECT_LT(maxErr, 1e-12);
}

TEST(OfdmModulator, EnergyIsPreserved) {
    OfdmParams demo = loadConfig(sourcePath("configs/demo.json"))->ofdm;
    const OfdmParams cases[] = {OfdmParams{}, demo};
    for (const OfdmParams& params : cases) {
        FrameLayout layout(params);
        const OfdmModulator mod(layout);
        CVec data = qpskData(layout, 20261215, 54);
        const auto nFft = static_cast<std::size_t>(layout.nFft());
        const auto gridCount = static_cast<std::size_t>(layout.nSymbols()) * nFft;
        CVec grid(gridCount, cf64{0.0, 0.0});
        mod.buildGrid(data, grid);
        CVec time(static_cast<std::size_t>(layout.samplesPerFrame()), cf64{0.0, 0.0});
        mod.modulate(grid, time);

        const auto cp = static_cast<std::size_t>(layout.cpLen());
        const auto sps = static_cast<std::size_t>(layout.samplesPerSymbol());
        for (std::size_t m = 0; m < static_cast<std::size_t>(layout.nSymbols()); ++m) {
            double gridEnergy = 0.0;
            double timeEnergy = 0.0;
            for (std::size_t k = 0; k < nFft; ++k) gridEnergy += std::norm(grid[m * nFft + k]);
            for (std::size_t n = 0; n < nFft; ++n) timeEnergy += std::norm(time[m * sps + cp + n]);
            ASSERT_GT(gridEnergy, 0.0) << "symbol " << m;
            EXPECT_LT(std::abs(timeEnergy - gridEnergy) / gridEnergy, 1e-12) << "symbol " << m;
        }
    }
}

TEST(OfdmModulator, AverageSamplePower) {
    FrameLayout layout{OfdmParams{}};
    const OfdmModulator mod(layout);
    ASSERT_EQ(layout.nFft(), 256);
    ASSERT_EQ(layout.nActive(), 200);
    CVec data = qpskData(layout, 20261215, 55);
    const auto nFft = static_cast<std::size_t>(layout.nFft());
    const auto gridCount = static_cast<std::size_t>(layout.nSymbols()) * nFft;
    CVec grid(gridCount, cf64{0.0, 0.0});
    mod.buildGrid(data, grid);
    CVec time(static_cast<std::size_t>(layout.samplesPerFrame()), cf64{0.0, 0.0});
    mod.modulate(grid, time);

    const auto cp = static_cast<std::size_t>(layout.cpLen());
    const auto sps = static_cast<std::size_t>(layout.samplesPerSymbol());
    double totalPower = 0.0;
    for (std::size_t m = 0; m < static_cast<std::size_t>(layout.nSymbols()); ++m) {
        for (std::size_t n = 0; n < nFft; ++n) {
            totalPower += std::norm(time[m * sps + cp + n]);
        }
    }
    const double average = totalPower / static_cast<double>(gridCount);
    EXPECT_NEAR(average, 0.78125, 1e-12);
}

TEST(OfdmModulator, ForwardFftReturnsTheGrid) {
    FrameLayout layout{OfdmParams{}};
    const OfdmModulator mod(layout);
    CVec data = qpskData(layout, 20261215, 56);
    const auto nFft = static_cast<std::size_t>(layout.nFft());
    const auto gridCount = static_cast<std::size_t>(layout.nSymbols()) * nFft;
    CVec grid(gridCount, cf64{0.0, 0.0});
    mod.buildGrid(data, grid);
    CVec time(static_cast<std::size_t>(layout.samplesPerFrame()), cf64{0.0, 0.0});
    mod.modulate(grid, time);

    const auto engine = makeFftEngine(nFft);
    const auto cp = static_cast<std::size_t>(layout.cpLen());
    const auto sps = static_cast<std::size_t>(layout.samplesPerSymbol());
    double timeEnergy = 0.0;
    for (const cf64& sample : time) timeEnergy += std::norm(sample);
    EXPECT_GT(timeEnergy, 0.0);
    CVec recovered(nFft, cf64{0.0, 0.0});
    double maxErr = 0.0;
    for (std::size_t m = 0; m < static_cast<std::size_t>(layout.nSymbols()); ++m) {
        const std::span<const cf64> useful(time.data() + m * sps + cp, nFft);
        engine->forward(useful, recovered);
        for (std::size_t k = 0; k < nFft; ++k) {
            maxErr = std::max(maxErr, std::abs(recovered[k] - grid[m * nFft + k]));
        }
    }
    EXPECT_LT(maxErr, 1e-12);
}

TEST(OfdmModulator, SymbolsAreIndependent) {
    FrameLayout layout{OfdmParams{}};
    const OfdmModulator mod(layout);
    CVec data = qpskData(layout, 20261215, 57);
    const auto nFft = static_cast<std::size_t>(layout.nFft());
    const auto gridCount = static_cast<std::size_t>(layout.nSymbols()) * nFft;
    CVec gridA(gridCount, cf64{0.0, 0.0});
    CVec timeA(static_cast<std::size_t>(layout.samplesPerFrame()), cf64{0.0, 0.0});
    mod.buildGrid(data, gridA);
    mod.modulate(gridA, timeA);

    CVec dataB = data;
    const auto dataPerSymbol = static_cast<std::size_t>(layout.dataRePerSymbol());
    const auto changedSymbol = static_cast<std::size_t>(5);
    ASSERT_LT(changedSymbol, static_cast<std::size_t>(layout.nSymbols()));
    for (std::size_t d = 0; d < dataPerSymbol; ++d) {
        dataB[changedSymbol * dataPerSymbol + d] += cf64{1.0, -0.5};
    }
    CVec gridB(gridCount, cf64{0.0, 0.0});
    CVec timeB(static_cast<std::size_t>(layout.samplesPerFrame()), cf64{0.0, 0.0});
    mod.buildGrid(dataB, gridB);
    mod.modulate(gridB, timeB);

    const auto sps = static_cast<std::size_t>(layout.samplesPerSymbol());
    const std::size_t first = changedSymbol * sps;
    const std::size_t last = (changedSymbol + 1) * sps;
    ASSERT_EQ(sps, 274u);
    ASSERT_LT(last, timeA.size());
    for (std::size_t i = 0; i < timeA.size(); ++i) {
        if (i >= first && i < last) continue;
        EXPECT_EQ(timeA[i], timeB[i]) << "sample " << i;
    }
    std::size_t changedSamples = 0;
    for (std::size_t i = first; i < last; ++i) {
        if (timeA[i] != timeB[i]) ++changedSamples;
    }
    EXPECT_GT(changedSamples, 0u);
}

TEST(OfdmModulator, LayoutMayBeDestroyed) {
    const OfdmParams p;
    std::unique_ptr<OfdmModulator> mod;
    {
        FrameLayout temporaryLayout(p);
        mod = std::make_unique<OfdmModulator>(temporaryLayout);
    }

    FrameLayout referenceLayout(p);
    const OfdmModulator reference(referenceLayout);
    CVec data = qpskData(referenceLayout, 20261215, 58);
    const auto nFft = static_cast<std::size_t>(referenceLayout.nFft());
    const auto gridCount = static_cast<std::size_t>(referenceLayout.nSymbols()) * nFft;
    const auto timeCount = static_cast<std::size_t>(referenceLayout.samplesPerFrame());
    CVec grid(gridCount, cf64{0.0, 0.0});
    CVec time(timeCount, cf64{0.0, 0.0});
    CVec refGrid(gridCount, cf64{0.0, 0.0});
    CVec refTime(timeCount, cf64{0.0, 0.0});
    mod->buildGrid(data, grid);
    mod->modulate(grid, time);
    reference.buildGrid(data, refGrid);
    reference.modulate(refGrid, refTime);

    EXPECT_EQ(grid, refGrid);
    double gridEnergy = 0.0;
    double timeEnergy = 0.0;
    for (const cf64& value : grid) gridEnergy += std::norm(value);
    for (const cf64& value : time) timeEnergy += std::norm(value);
    EXPECT_GT(gridEnergy, 0.0);
    EXPECT_GT(timeEnergy, 0.0);
    double maxErr = 0.0;
    for (std::size_t i = 0; i < time.size(); ++i) {
        maxErr = std::max(maxErr, std::abs(time[i] - refTime[i]));
    }
    EXPECT_LT(maxErr, 1e-12);
}

TEST(OfdmModulator, WrongSizesThrow) {
    FrameLayout layout{OfdmParams{}};
    const OfdmModulator mod(layout);
    const auto dataCount = static_cast<std::size_t>(layout.dataRePerFrame());
    const auto gridCount = static_cast<std::size_t>(layout.nSymbols()) *
                           static_cast<std::size_t>(layout.nFft());
    const auto timeCount = static_cast<std::size_t>(layout.samplesPerFrame());
    ASSERT_GT(dataCount, 1u);
    ASSERT_GT(gridCount, 1u);
    ASSERT_GT(timeCount, 1u);

    CVec goodData(dataCount, cf64{1.0, 0.0});
    CVec shortData(dataCount - 1, cf64{1.0, 0.0});
    CVec longData(dataCount + 1, cf64{1.0, 0.0});
    CVec goodGrid(gridCount, cf64{0.0, 0.0});
    CVec shortGrid(gridCount - 1, cf64{0.0, 0.0});
    CVec longGrid(gridCount + 1, cf64{0.0, 0.0});
    CVec goodTime(timeCount, cf64{0.0, 0.0});
    CVec shortTime(timeCount - 1, cf64{0.0, 0.0});
    CVec longTime(timeCount + 1, cf64{0.0, 0.0});

    EXPECT_THROW(mod.buildGrid(shortData, goodGrid), std::invalid_argument);
    EXPECT_THROW(mod.buildGrid(longData, goodGrid), std::invalid_argument);
    EXPECT_THROW(mod.buildGrid(goodData, shortGrid), std::invalid_argument);
    EXPECT_THROW(mod.buildGrid(goodData, longGrid), std::invalid_argument);
    EXPECT_THROW(mod.modulate(shortGrid, goodTime), std::invalid_argument);
    EXPECT_THROW(mod.modulate(longGrid, goodTime), std::invalid_argument);
    EXPECT_THROW(mod.modulate(goodGrid, shortTime), std::invalid_argument);
    EXPECT_THROW(mod.modulate(goodGrid, longTime), std::invalid_argument);
}

TEST(OfdmModulator, GoldenData) {
    json j;
    {
        std::ifstream in(sourcePath("tests/golden/ofdm_tx.json"));
        ASSERT_TRUE(in.good());
        in >> j;
    }

    std::size_t framesChecked = 0;
    for (const auto& entry : j.at("frames")) {
        const std::string name = entry.at("name").get<std::string>();
        if (!entry.contains("grid") || !entry.contains("time")) continue;
        ++framesChecked;

        const OfdmParams params = paramsFromGolden(entry);
        FrameLayout layout(params);
        const OfdmModulator mod(layout);

        PacketParams packet;
        packet.payloadBitsPerPacket = entry.at("payload_bits").get<int>();
        const BitSource source(packet);
        const auto seed = entry.at("seed").get<std::uint64_t>();
        const auto stream = entry.at("stream").get<std::uint64_t>();
        const auto frameBits = static_cast<std::size_t>(entry.at("frame_bits").get<int>());
        Bits bits(frameBits, 0);
        Rng rng(seed, stream);
        source.fillFrame(rng, bits);

        const QamModulator qam(static_cast<Modulation>(entry.at("modulation").get<int>()));
        const auto k = static_cast<std::size_t>(qam.bitsPerSymbol());
        ASSERT_EQ(bits.size() % k, 0u) << name;
        CVec data(bits.size() / k);
        qam.map(bits, data);
        ASSERT_EQ(data.size(), static_cast<std::size_t>(layout.dataRePerFrame())) << name;

        CVec grid(static_cast<std::size_t>(layout.nSymbols()) * static_cast<std::size_t>(layout.nFft()),
                  cf64{0.0, 0.0});
        mod.buildGrid(data, grid);
        CVec time(static_cast<std::size_t>(layout.samplesPerFrame()), cf64{0.0, 0.0});
        mod.modulate(grid, time);

        const auto& expectedGrid = entry.at("grid");
        const auto& expectedTime = entry.at("time");
        const double gridErr = maxComponentError(grid, expectedGrid, name + " grid");
        const double timeErr = maxComponentError(time, expectedTime, name + " time");
        const double maxErr = std::max(gridErr, timeErr);
        const double maxVal = std::max(maxComponentValue(expectedGrid), maxComponentValue(expectedTime));
        ASSERT_GT(maxVal, 0.0) << name;
        EXPECT_LT(maxErr / maxVal, 1e-9) << name << " maxErr=" << maxErr << " maxVal=" << maxVal;
    }
    EXPECT_GT(framesChecked, 0u);

    std::size_t tonesChecked = 0;
    for (const auto& entry : j.at("tones")) {
        ++tonesChecked;
        const int bin = entry.at("bin").get<int>();
        const OfdmParams params = paramsFromGolden(entry);
        FrameLayout layout(params);
        const OfdmModulator mod(layout);
        const auto nFft = static_cast<std::size_t>(layout.nFft());
        ASSERT_GE(bin, 0) << "bin " << bin;
        ASSERT_LT(static_cast<std::size_t>(bin), nFft) << "bin " << bin;

        CVec grid(static_cast<std::size_t>(layout.nSymbols()) * nFft, cf64{0.0, 0.0});
        grid[static_cast<std::size_t>(bin)] = cf64{1.0, 0.0};
        CVec time(static_cast<std::size_t>(layout.samplesPerFrame()), cf64{0.0, 0.0});
        mod.modulate(grid, time);

        const auto& expectedTime = entry.at("time");
        const double err = maxComponentError(time, expectedTime, "tone bin " + std::to_string(bin));
        const double maxVal = maxComponentValue(expectedTime);
        ASSERT_GT(maxVal, 0.0) << "bin " << bin;
        EXPECT_LT(err / maxVal, 1e-9) << "bin " << bin << " maxErr=" << err << " maxVal=" << maxVal;
    }
    EXPECT_GT(tonesChecked, 0u);
}

}  // namespace
}  // namespace ofdm
