// Unit tests for the OFDM receiver and data extraction.
// Spec: [OFDM-3], [GRID-3], section 5 of activity 2.4.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "ofdm/core/config.hpp"
#include "ofdm/core/rng.hpp"
#include "ofdm/core/types.hpp"
#include "ofdm/phy/bit_source.hpp"
#include "ofdm/phy/frame_layout.hpp"
#include "ofdm/phy/ofdm_demodulator.hpp"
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

double maxAbsDiff(const CVec& a, const CVec& b) {
    double maxDiff = 0.0;
    const std::size_t count = std::min(a.size(), b.size());
    for (std::size_t i = 0; i < count; ++i) maxDiff = std::max(maxDiff, std::abs(a[i] - b[i]));
    return maxDiff;
}

double totalEnergy(const CVec& values) {
    double energy = 0.0;
    for (const cf64& value : values) energy += std::norm(value);
    return energy;
}

CVec parseComplexList(const json& list) {
    CVec values;
    values.reserve(list.size());
    for (const auto& pair : list) {
        values.emplace_back(pair.at(0).get<double>(), pair.at(1).get<double>());
    }
    return values;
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

void addDisturbance(CVec& time, double strength) {
    for (std::size_t i = 0; i < time.size(); ++i) {
        const auto n = static_cast<std::uint64_t>(i);
        const auto n2 = n * n;
        const auto n3 = n2 * n;
        const auto reInt = static_cast<std::int64_t>(n2 % 101u) - 50;
        const auto imInt = static_cast<std::int64_t>(n3 % 103u) - 51;
        const double re = strength * static_cast<double>(reInt) / 50.0;
        const double im = strength * static_cast<double>(imInt) / 50.0;
        time[i] += cf64{re, im};
    }
}

TEST(OfdmDemodulator, ReturnsTheGrid) {
    OfdmParams demo = loadConfig(sourcePath("configs/demo.json"))->ofdm;
    const OfdmParams cases[] = {OfdmParams{}, demo};
    for (const OfdmParams& params : cases) {
        FrameLayout layout(params);
        const OfdmModulator tx(layout);
        const OfdmDemodulator rx(layout);
        CVec data = qpskData(layout, 20261223, 60);
        CVec grid(static_cast<std::size_t>(layout.nSymbols()) * static_cast<std::size_t>(layout.nFft()),
                  cf64{0.0, 0.0});
        tx.buildGrid(data, grid);
        CVec time(static_cast<std::size_t>(layout.samplesPerFrame()), cf64{0.0, 0.0});
        tx.modulate(grid, time);
        CVec recovered(grid.size(), cf64{0.0, 0.0});
        rx.demodulate(time, recovered);
        EXPECT_LT(maxAbsDiff(grid, recovered), 1e-12);
    }
}

TEST(OfdmDemodulator, SingleTone) {
    OfdmParams p;
    p.nFft = 256;
    p.nActiveSubcarriers = 200;
    p.nCp = 18;
    p.nSymbolsPerFrame = 1;
    p.pilotSpacing = 8;
    FrameLayout layout(p);
    const OfdmDemodulator rx(layout);
    const auto nFft = static_cast<std::size_t>(layout.nFft());
    const auto cp = static_cast<std::size_t>(layout.cpLen());
    const double pi = std::acos(-1.0);
    const double scale = std::sqrt(static_cast<double>(nFft));

    for (const std::size_t tone : {0u, 1u, 13u, 127u, 255u}) {
        CVec time(static_cast<std::size_t>(layout.samplesPerFrame()), cf64{0.0, 0.0});
        for (std::size_t n = 0; n < nFft; ++n) {
            const double angle = 2.0 * pi * static_cast<double>(tone) * static_cast<double>(n) /
                                 static_cast<double>(nFft);
            time[cp + n] = cf64{std::cos(angle) / scale, std::sin(angle) / scale};
        }
        CVec grid(nFft, cf64{0.0, 0.0});
        rx.demodulate(time, grid);
        for (std::size_t k = 0; k < nFft; ++k) {
            const cf64 expected = (k == tone) ? cf64{1.0, 0.0} : cf64{0.0, 0.0};
            EXPECT_LT(std::abs(grid[k] - expected), 1e-12) << "tone " << tone << " bin " << k;
        }
    }
}

TEST(OfdmDemodulator, PrefixIsIgnored) {
    FrameLayout layout{OfdmParams{}};
    const OfdmModulator tx(layout);
    const OfdmDemodulator rx(layout);
    CVec data = qpskData(layout, 20261223, 61);
    CVec grid(static_cast<std::size_t>(layout.nSymbols()) * static_cast<std::size_t>(layout.nFft()),
              cf64{0.0, 0.0});
    tx.buildGrid(data, grid);
    CVec time(static_cast<std::size_t>(layout.samplesPerFrame()), cf64{0.0, 0.0});
    tx.modulate(grid, time);

    CVec originalGrid(grid.size(), cf64{0.0, 0.0});
    rx.demodulate(time, originalGrid);
    EXPECT_GT(totalEnergy(originalGrid), 0.0);

    CVec corrupted = time;
    const auto samplesPerSymbol = static_cast<std::size_t>(layout.samplesPerSymbol());
    const auto cp = static_cast<std::size_t>(layout.cpLen());
    for (std::size_t m = 0; m < static_cast<std::size_t>(layout.nSymbols()); ++m) {
        for (std::size_t i = 0; i < cp; ++i) {
            corrupted[m * samplesPerSymbol + i] = cf64{static_cast<double>(m * 100 + i) + 0.25, -7.5};
        }
    }
    CVec corruptedGrid(grid.size(), cf64{0.0, 0.0});
    rx.demodulate(corrupted, corruptedGrid);
    for (std::size_t i = 0; i < originalGrid.size(); ++i) {
        EXPECT_EQ(corruptedGrid[i], originalGrid[i]) << "index " << i;
    }
}

TEST(OfdmDemodulator, DelayInsideThePrefix) {
    FrameLayout layout{OfdmParams{}};
    const OfdmModulator tx(layout);
    const OfdmDemodulator rx(layout);
    CVec data = qpskData(layout, 20261223, 62);
    const auto nFft = static_cast<std::size_t>(layout.nFft());
    const auto nSymbols = static_cast<std::size_t>(layout.nSymbols());
    CVec grid(nSymbols * nFft, cf64{0.0, 0.0});
    tx.buildGrid(data, grid);
    CVec time(static_cast<std::size_t>(layout.samplesPerFrame()), cf64{0.0, 0.0});
    tx.modulate(grid, time);

    const double pi = std::acos(-1.0);
    for (const std::size_t delay : {1u, 10u, 18u}) {
        CVec delayed(time.size(), cf64{0.0, 0.0});
        for (std::size_t i = delay; i < time.size(); ++i) delayed[i] = time[i - delay];
        CVec recovered(grid.size(), cf64{0.0, 0.0});
        rx.demodulate(delayed, recovered);
        for (std::size_t m = 0; m < nSymbols; ++m) {
            for (std::size_t k = 0; k < nFft; ++k) {
                const double angle = -2.0 * pi * static_cast<double>(k) * static_cast<double>(delay) /
                                     static_cast<double>(nFft);
                const cf64 phase{std::cos(angle), std::sin(angle)};
                const cf64 expected = grid[m * nFft + k] * phase;
                EXPECT_LT(std::abs(recovered[m * nFft + k] - expected), 1e-12)
                    << "delay " << delay << " symbol " << m << " bin " << k;
            }
        }
    }
}

TEST(OfdmDemodulator, NullBinsAreKept) {
    FrameLayout layout{OfdmParams{}};
    const OfdmModulator tx(layout);
    const OfdmDemodulator rx(layout);
    const auto nFft = static_cast<std::size_t>(layout.nFft());
    const auto gridCount = static_cast<std::size_t>(layout.nSymbols()) * nFft;
    ASSERT_FALSE(layout.nullBins().empty());
    const auto bin = static_cast<std::size_t>(layout.nullBins().front());
    CVec grid(gridCount, cf64{0.0, 0.0});
    grid[bin] = cf64{2.5, -1.75};
    CVec time(static_cast<std::size_t>(layout.samplesPerFrame()), cf64{0.0, 0.0});
    tx.modulate(grid, time);
    CVec recovered(gridCount, cf64{0.0, 0.0});
    rx.demodulate(time, recovered);
    EXPECT_LT(std::abs(recovered[bin] - grid[bin]), 1e-12);
}

TEST(OfdmDemodulator, EnergyIsPreserved) {
    FrameLayout layout{OfdmParams{}};
    const OfdmDemodulator rx(layout);
    const auto nFft = static_cast<std::size_t>(layout.nFft());
    const auto cp = static_cast<std::size_t>(layout.cpLen());
    const auto samplesPerSymbol = static_cast<std::size_t>(layout.samplesPerSymbol());
    CVec time(static_cast<std::size_t>(layout.samplesPerFrame()), cf64{0.0, 0.0});
    Bits bits(time.size() * 2, 0);
    Rng rng(20261223, 63);
    rng.bits(bits);
    for (std::size_t i = 0; i < time.size(); ++i) {
        const double re = (bits[2 * i] != 0 ? 0.5 : -0.5);
        const double im = (bits[2 * i + 1] != 0 ? 0.5 : -0.5);
        time[i] = cf64{re, im};
    }
    CVec grid(static_cast<std::size_t>(layout.nSymbols()) * nFft, cf64{0.0, 0.0});
    rx.demodulate(time, grid);
    for (std::size_t m = 0; m < static_cast<std::size_t>(layout.nSymbols()); ++m) {
        double timeEnergy = 0.0;
        double gridEnergy = 0.0;
        for (std::size_t n = 0; n < nFft; ++n) timeEnergy += std::norm(time[m * samplesPerSymbol + cp + n]);
        for (std::size_t k = 0; k < nFft; ++k) gridEnergy += std::norm(grid[m * nFft + k]);
        ASSERT_GT(timeEnergy, 0.0) << "symbol " << m;
        EXPECT_LT(std::abs(gridEnergy - timeEnergy) / timeEnergy, 1e-12) << "symbol " << m;
    }
}

TEST(OfdmDemodulator, NoPrefix) {
    OfdmParams p = loadConfig(sourcePath("configs/demo.json"))->ofdm;
    p.nCp = 0;
    p.nSymbolsPerFrame = 3;
    FrameLayout layout(p);
    const OfdmModulator tx(layout);
    const OfdmDemodulator rx(layout);
    CVec data = qpskData(layout, 20261223, 64);
    CVec grid(static_cast<std::size_t>(layout.nSymbols()) * static_cast<std::size_t>(layout.nFft()),
              cf64{0.0, 0.0});
    tx.buildGrid(data, grid);
    CVec time(static_cast<std::size_t>(layout.samplesPerFrame()), cf64{0.0, 0.0});
    tx.modulate(grid, time);
    EXPECT_EQ(time.size(), grid.size());
    EXPECT_GT(totalEnergy(time), 0.0);
    CVec recovered(grid.size(), cf64{0.0, 0.0});
    rx.demodulate(time, recovered);
    EXPECT_GT(totalEnergy(recovered), 0.0);
    EXPECT_LT(maxAbsDiff(grid, recovered), 1e-12);
}

TEST(OfdmDemodulator, ExtractDataOrder) {
    OfdmParams demo = loadConfig(sourcePath("configs/demo.json"))->ofdm;
    const OfdmParams cases[] = {OfdmParams{}, demo};
    for (const OfdmParams& params : cases) {
        FrameLayout layout(params);
        const OfdmModulator tx(layout);
        const auto dataCount = static_cast<std::size_t>(layout.dataRePerFrame());
        CVec data(dataCount);
        for (std::size_t i = 0; i < dataCount; ++i) data[i] = cf64{static_cast<double>(i) + 1.0, 0.0};
        CVec grid(static_cast<std::size_t>(layout.nSymbols()) * static_cast<std::size_t>(layout.nFft()),
                  cf64{0.0, 0.0});
        tx.buildGrid(data, grid);
        CVec extracted(dataCount, cf64{0.0, 0.0});
        extractData(layout, grid, extracted);
        for (std::size_t i = 0; i < dataCount; ++i) {
            EXPECT_EQ(extracted[i], data[i]) << "index " << i;
        }
    }
}

TEST(OfdmDemodulator, LayoutMayBeDestroyed) {
    const OfdmParams p;
    std::unique_ptr<OfdmDemodulator> rx;
    {
        FrameLayout temporaryLayout(p);
        rx = std::make_unique<OfdmDemodulator>(temporaryLayout);
    }
    FrameLayout layout(p);
    const OfdmModulator tx(layout);
    const OfdmDemodulator reference(layout);
    CVec data = qpskData(layout, 20261223, 65);
    CVec grid(static_cast<std::size_t>(layout.nSymbols()) * static_cast<std::size_t>(layout.nFft()),
              cf64{0.0, 0.0});
    tx.buildGrid(data, grid);
    CVec time(static_cast<std::size_t>(layout.samplesPerFrame()), cf64{0.0, 0.0});
    tx.modulate(grid, time);
    EXPECT_GT(totalEnergy(time), 0.0);
    CVec recovered(grid.size(), cf64{0.0, 0.0});
    CVec referenceGrid(grid.size(), cf64{0.0, 0.0});
    rx->demodulate(time, recovered);
    reference.demodulate(time, referenceGrid);
    EXPECT_GT(totalEnergy(recovered), 0.0);
    EXPECT_LT(maxAbsDiff(referenceGrid, recovered), 1e-12);
}

TEST(OfdmDemodulator, WrongSizesThrow) {
    FrameLayout layout{OfdmParams{}};
    const OfdmDemodulator rx(layout);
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

    EXPECT_THROW(rx.demodulate(shortTime, goodGrid), std::invalid_argument);
    EXPECT_THROW(rx.demodulate(longTime, goodGrid), std::invalid_argument);
    EXPECT_THROW(rx.demodulate(goodTime, shortGrid), std::invalid_argument);
    EXPECT_THROW(rx.demodulate(goodTime, longGrid), std::invalid_argument);
    EXPECT_THROW(extractData(layout, shortGrid, goodData), std::invalid_argument);
    EXPECT_THROW(extractData(layout, longGrid, goodData), std::invalid_argument);
    EXPECT_THROW(extractData(layout, goodGrid, shortData), std::invalid_argument);
    EXPECT_THROW(extractData(layout, goodGrid, longData), std::invalid_argument);
}

FrameResult runLoopback(const ConfigPtr& cfg, Modulation modulation, std::size_t frames, std::uint64_t stream) {
    FrameLayout layout(cfg->ofdm);
    const OfdmModulator tx(layout);
    const OfdmDemodulator rx(layout);
    const BitSource source(cfg->packet);
    const QamModulator qam(modulation);

    const auto nFft = static_cast<std::size_t>(layout.nFft());
    const auto nSymbols = static_cast<std::size_t>(layout.nSymbols());
    const auto dataCount = static_cast<std::size_t>(layout.dataRePerFrame());
    const auto k = static_cast<std::size_t>(qam.bitsPerSymbol());
    const auto frameBits = dataCount * k;

    Bits sent(frameBits, 0);
    Bits decided(frameBits, 0);
    CVec dataTx(dataCount, cf64{0.0, 0.0});
    CVec dataRx(dataCount, cf64{0.0, 0.0});
    CVec gridTx(nSymbols * nFft, cf64{0.0, 0.0});
    CVec gridRx(nSymbols * nFft, cf64{0.0, 0.0});
    CVec time(static_cast<std::size_t>(layout.samplesPerFrame()), cf64{0.0, 0.0});
    Rng rng(cfg->seed, stream);

    FrameResult total{};
    for (std::size_t frame = 0; frame < frames; ++frame) {
        source.fillFrame(rng, sent);
        qam.map(sent, dataTx);
        tx.buildGrid(dataTx, gridTx);
        tx.modulate(gridTx, time);
        rx.demodulate(time, gridRx);
        extractData(layout, gridRx, dataRx);
        qam.demapHard(dataRx, decided);
        const FrameResult result = source.countErrors(sent, decided, modulation);
        total.bits += result.bits;
        total.bitErrors += result.bitErrors;
        total.packets += result.packets;
        total.packetErrors += result.packetErrors;
        total.crcFailures += result.crcFailures;
        total.goodPayloadBits += result.goodPayloadBits;
    }
    return total;
}

void expectClean(const FrameResult& result) {
    EXPECT_GT(result.bits, 0);
    EXPECT_GT(result.packets, 0);
    EXPECT_EQ(result.bitErrors, 0);
    EXPECT_EQ(result.packetErrors, 0);
    EXPECT_EQ(result.crcFailures, 0);
}

TEST(Loopback, Qpsk) {
    const ConfigPtr cfg = loadConfig(sourcePath("configs/default.json"));
    const FrameResult result = runLoopback(cfg, Modulation::QPSK, 1000, 100);
    EXPECT_EQ(result.bits, 4160000);
    EXPECT_EQ(result.packets, 4000);
    expectClean(result);
}

TEST(Loopback, Qam16) {
    const ConfigPtr cfg = loadConfig(sourcePath("configs/default.json"));
    const FrameResult result = runLoopback(cfg, Modulation::QAM16, 1000, 101);
    EXPECT_EQ(result.bits, 9360000);
    EXPECT_EQ(result.packets, 9000);
    expectClean(result);
}

TEST(Loopback, Qam64) {
    const ConfigPtr cfg = loadConfig(sourcePath("configs/default.json"));
    const FrameResult result = runLoopback(cfg, Modulation::QAM64, 1000, 102);
    EXPECT_EQ(result.bits, 14560000);
    EXPECT_EQ(result.packets, 14000);
    expectClean(result);
}

TEST(Loopback, DemoConfiguration) {
    const ConfigPtr cfg = loadConfig(sourcePath("configs/demo.json"));
    const FrameResult qpsk = runLoopback(cfg, Modulation::QPSK, 100, 110);
    const FrameResult qam16 = runLoopback(cfg, Modulation::QAM16, 100, 111);
    const FrameResult qam64 = runLoopback(cfg, Modulation::QAM64, 100, 112);
    EXPECT_EQ(qpsk.bits, 104000);
    EXPECT_EQ(qam16.bits, 208000);
    EXPECT_EQ(qam64.bits, 312000);
    expectClean(qpsk);
    expectClean(qam16);
    expectClean(qam64);
}

TEST(OfdmDemodulator, GoldenData) {
    json j;
    {
        std::ifstream in(sourcePath("tests/golden/ofdm_rx.json"));
        ASSERT_TRUE(in.good());
        in >> j;
    }

    std::size_t rawChecked = 0;
    for (const auto& entry : j.at("raw")) {
        ++rawChecked;
        const std::string name = entry.at("name").get<std::string>();
        const OfdmParams params = paramsFromGolden(entry);
        FrameLayout layout(params);
        const OfdmDemodulator rx(layout);
        const CVec received = parseComplexList(entry.at("received"));
        const auto gridCount = static_cast<std::size_t>(layout.nSymbols()) *
                               static_cast<std::size_t>(layout.nFft());
        ASSERT_EQ(received.size(), static_cast<std::size_t>(layout.samplesPerFrame())) << name;
        CVec grid(gridCount, cf64{0.0, 0.0});
        rx.demodulate(received, grid);
        const CVec expected = parseComplexList(entry.at("grid"));
        ASSERT_EQ(expected.size(), grid.size()) << name;
        double maxErr = 0.0;
        double maxVal = 0.0;
        for (std::size_t i = 0; i < grid.size(); ++i) {
            maxErr = std::max(maxErr, std::abs(grid[i] - expected[i]));
            maxVal = std::max(maxVal, std::abs(expected[i].real()));
            maxVal = std::max(maxVal, std::abs(expected[i].imag()));
        }
        ASSERT_GT(maxVal, 0.0) << name;
        EXPECT_LT(maxErr / maxVal, 1e-9) << name << " maxErr=" << maxErr << " maxVal=" << maxVal;
    }
    EXPECT_GT(rawChecked, 0u);

    std::size_t framesChecked = 0;
    for (const auto& entry : j.at("frames")) {
        ++framesChecked;
        const std::string name = entry.at("name").get<std::string>();
        const OfdmParams params = paramsFromGolden(entry);
        FrameLayout layout(params);
        const OfdmModulator tx(layout);
        const OfdmDemodulator rx(layout);

        PacketParams packet;
        packet.payloadBitsPerPacket = entry.at("payload_bits").get<int>();
        const BitSource source(packet);
        const auto seed = entry.at("seed").get<std::uint64_t>();
        const auto stream = entry.at("stream").get<std::uint64_t>();
        const auto frameBits = static_cast<std::size_t>(entry.at("frame_bits").get<int>());
        Bits sent(frameBits, 0);
        Rng rng(seed, stream);
        source.fillFrame(rng, sent);

        const QamModulator qam(static_cast<Modulation>(entry.at("modulation").get<int>()));
        const auto k = static_cast<std::size_t>(qam.bitsPerSymbol());
        ASSERT_EQ(sent.size() % k, 0u) << name;
        CVec dataTx(sent.size() / k);
        qam.map(sent, dataTx);
        ASSERT_EQ(dataTx.size(), static_cast<std::size_t>(layout.dataRePerFrame())) << name;

        const auto gridCount = static_cast<std::size_t>(layout.nSymbols()) *
                               static_cast<std::size_t>(layout.nFft());
        CVec gridTx(gridCount, cf64{0.0, 0.0});
        tx.buildGrid(dataTx, gridTx);
        CVec time(static_cast<std::size_t>(layout.samplesPerFrame()), cf64{0.0, 0.0});
        tx.modulate(gridTx, time);
        addDisturbance(time, entry.at("strength").get<double>());

        CVec gridRx(gridCount, cf64{0.0, 0.0});
        rx.demodulate(time, gridRx);
        CVec dataRx(static_cast<std::size_t>(layout.dataRePerFrame()), cf64{0.0, 0.0});
        extractData(layout, gridRx, dataRx);
        Bits decided(dataRx.size() * k, 0);
        qam.demapHard(dataRx, decided);
        const FrameResult result = source.countErrors(sent, decided, qam.modulation());

        const std::string expectedDecided = entry.at("decided").get<std::string>();
        ASSERT_EQ(expectedDecided.size(), decided.size()) << name;
        std::size_t mismatches = 0;
        for (std::size_t i = 0; i < decided.size(); ++i) {
            const char actual = decided[i] != 0 ? '1' : '0';
            if (actual != expectedDecided[i]) ++mismatches;
        }
        EXPECT_EQ(mismatches, 0u) << name;

        EXPECT_EQ(result.bits, entry.at("bits").get<std::int64_t>()) << name;
        EXPECT_EQ(result.bitErrors, entry.at("bit_errors").get<std::int64_t>()) << name;
        EXPECT_EQ(result.packets, entry.at("packets").get<std::int64_t>()) << name;
        EXPECT_EQ(result.packetErrors, entry.at("packet_errors").get<std::int64_t>()) << name;
        EXPECT_EQ(result.crcFailures, entry.at("crc_failures").get<std::int64_t>()) << name;
        EXPECT_EQ(result.goodPayloadBits, entry.at("good_payload_bits").get<std::int64_t>()) << name;
    }
    EXPECT_GT(framesChecked, 0u);
}

}  // namespace
}  // namespace ofdm
