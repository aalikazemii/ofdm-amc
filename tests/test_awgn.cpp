// Unit tests for the AWGN channel, SNR convention, overhead and first AWGN BER points.
// Spec: [CH-4], [CH-5], [SNR-1], [MET-2], [MET-3], section 5 of activity 2.5.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "ofdm/channel/awgn_channel.hpp"
#include "ofdm/core/config.hpp"
#include "ofdm/core/conventions.hpp"
#include "ofdm/core/rng.hpp"
#include "ofdm/core/types.hpp"
#include "ofdm/phy/bit_source.hpp"
#include "ofdm/phy/frame_layout.hpp"
#include "ofdm/phy/ofdm_demodulator.hpp"
#include "ofdm/phy/ofdm_modulator.hpp"
#include "ofdm/phy/qam_modulator.hpp"
#include "ofdm/sim/metrics.hpp"

namespace ofdm {
namespace {

using json = nlohmann::json;

std::string sourcePath(const std::string& rel) { return std::string(OFDM_SOURCE_DIR) + "/" + rel; }

OfdmParams paramsFromGolden(const json& entry) {
    OfdmParams p;
    p.nFft = entry.at("n_fft").get<int>();
    p.nActiveSubcarriers = entry.at("n_active").get<int>();
    p.nCp = entry.at("n_cp").get<int>();
    p.nSymbolsPerFrame = entry.at("n_symbols").get<int>();
    p.pilotSpacing = entry.at("pilot_spacing").get<int>();
    return p;
}

std::vector<FrameResult> runFrames(const FrameLayout& layout, const PacketParams& packet, Modulation modulation,
                                   double snrDb, std::size_t frameCount, std::uint64_t seed,
                                   std::uint64_t stream, bool withNoise) {
    const OfdmModulator tx(layout);
    const OfdmDemodulator rx(layout);
    AwgnChannel channel;
    const BitSource source(packet);
    const QamModulator qam(modulation);

    const auto nFft = static_cast<std::size_t>(layout.nFft());
    const auto nSymbols = static_cast<std::size_t>(layout.nSymbols());
    const auto dataCount = static_cast<std::size_t>(layout.dataRePerFrame());
    const auto frameBits = dataCount * static_cast<std::size_t>(qam.bitsPerSymbol());
    const auto gridCount = nSymbols * nFft;
    const auto timeCount = static_cast<std::size_t>(layout.samplesPerFrame());
    const double variance = withNoise ? conv::noiseVarianceFromSnrDb(snrDb) : 0.0;

    Bits sent(frameBits, 0);
    Bits decided(frameBits, 0);
    CVec dataTx(dataCount, cf64{0.0, 0.0});
    CVec dataRx(dataCount, cf64{0.0, 0.0});
    CVec gridTx(gridCount, cf64{0.0, 0.0});
    CVec gridRx(gridCount, cf64{0.0, 0.0});
    CVec time(timeCount, cf64{0.0, 0.0});
    CVec received(timeCount, cf64{0.0, 0.0});
    Rng rng(seed, stream);

    std::vector<FrameResult> results;
    results.reserve(frameCount);
    for (std::size_t frame = 0; frame < frameCount; ++frame) {
        channel.advanceFrame(rng);
        source.fillFrame(rng, sent);
        qam.map(sent, dataTx);
        tx.buildGrid(dataTx, gridTx);
        tx.modulate(gridTx, time);
        channel.apply(time, received);
        if (withNoise) rng.addCawgn(received, variance);
        rx.demodulate(received, gridRx);
        extractData(layout, gridRx, dataRx);
        qam.demapHard(dataRx, decided);
        results.push_back(source.countErrors(sent, decided, modulation));
    }
    return results;
}

LinkMetrics accumulate(const std::vector<FrameResult>& results) {
    LinkMetrics metrics;
    for (const FrameResult& result : results) metrics.add(result);
    return metrics;
}

void expectRelative(double actual, double expected, double tolerance, const std::string& label) {
    ASSERT_GT(std::abs(expected), 0.0) << label;
    EXPECT_LE(std::abs(actual - expected) / std::abs(expected), tolerance)
        << label << " actual=" << actual << " expected=" << expected;
}

double runBer(const SimConfig& cfg, Modulation modulation, double snrDb, std::uint64_t stream) {
    const FrameLayout layout(cfg.ofdm);
    const std::vector<FrameResult> results =
        runFrames(layout, cfg.packet, modulation, snrDb, 200, 20261215, stream, true);
    const LinkMetrics metrics = accumulate(results);
    EXPECT_GT(metrics.bits, 0);
    return metrics.ber();
}

void expectCounts(const FrameResult& result, const json& expected, const std::string& label) {
    EXPECT_EQ(result.bits, expected.at("bits").get<std::int64_t>()) << label;
    EXPECT_EQ(result.bitErrors, expected.at("bit_errors").get<std::int64_t>()) << label;
    EXPECT_EQ(result.packets, expected.at("packets").get<std::int64_t>()) << label;
    EXPECT_EQ(result.packetErrors, expected.at("packet_errors").get<std::int64_t>()) << label;
    EXPECT_EQ(result.crcFailures, expected.at("crc_failures").get<std::int64_t>()) << label;
    EXPECT_EQ(result.goodPayloadBits, expected.at("good_payload_bits").get<std::int64_t>()) << label;
}

TEST(AwgnChannel, OutputEqualsInput) {
    const AwgnChannel channel;
    CVec x(300, cf64{0.0, 0.0});
    Bits bits(x.size() * 2, 0);
    Rng rng(20261215, 400);
    rng.bits(bits);
    for (std::size_t i = 0; i < x.size(); ++i) {
        x[i] = cf64{bits[2 * i] != 0 ? 1.25 : -0.75, bits[2 * i + 1] != 0 ? 0.5 : -2.0};
    }
    CVec y(x.size(), cf64{123.0, -456.0});
    channel.apply(x, y);
    ASSERT_EQ(y.size(), x.size());
    for (std::size_t i = 0; i < x.size(); ++i) EXPECT_EQ(y[i], x[i]) << "index " << i;
}

TEST(AwgnChannel, FrequencyResponseIsOne) {
    const AwgnChannel channel;
    CVec H(256, cf64{-7.0, 9.0});
    channel.frequencyResponse(H);
    const cf64 one{1.0, 0.0};
    for (std::size_t k = 0; k < H.size(); ++k) EXPECT_EQ(H[k], one) << "bin " << k;
}

TEST(AwgnChannel, NoDelay) {
    const AwgnChannel channel;
    EXPECT_EQ(channel.maxDelay(), 0);
}

TEST(AwgnChannel, DrawsNoRandomNumbers) {
    AwgnChannel channel;
    Rng used(20261215, 401);
    Rng unused(20261215, 401);
    channel.advanceFrame(used);
    Bits a(512, 0);
    Bits b(512, 0);
    used.bits(a);
    unused.bits(b);
    EXPECT_EQ(a, b);
}

TEST(AwgnChannel, WrongSizesThrow) {
    const AwgnChannel channel;
    CVec x(8, cf64{1.0, 0.0});
    CVec shortY(7, cf64{0.0, 0.0});
    CVec longY(9, cf64{0.0, 0.0});
    CVec shortX(7, cf64{1.0, 0.0});
    CVec longX(9, cf64{1.0, 0.0});
    CVec goodY(8, cf64{0.0, 0.0});
    EXPECT_THROW(channel.apply(x, shortY), std::invalid_argument);
    EXPECT_THROW(channel.apply(x, longY), std::invalid_argument);
    EXPECT_THROW(channel.apply(shortX, goodY), std::invalid_argument);
    EXPECT_THROW(channel.apply(longX, goodY), std::invalid_argument);
}

TEST(Awgn, NoiseVarianceFormula) {
    struct Case {
        double snrDb;
        double variance;
    };
    const Case cases[] = {{0.0, 1.0}, {10.0, 0.1}, {20.0, 0.01}, {3.0, 0.501187}};
    for (const Case& c : cases) {
        expectRelative(conv::noiseVarianceFromSnrDb(c.snrDb), c.variance, 1e-6,
                       "SNR " + std::to_string(c.snrDb) + " dB");
    }
}

TEST(Awgn, NoisePowerOnAllBins) {
    FrameLayout layout{OfdmParams{}};
    const OfdmDemodulator rx(layout);
    const auto nFft = static_cast<std::size_t>(layout.nFft());
    const auto nSymbols = static_cast<std::size_t>(layout.nSymbols());
    const auto timeCount = static_cast<std::size_t>(layout.samplesPerFrame());
    const auto& active = layout.activeBins();
    const auto& dataPos = layout.dataPositions();
    const auto& pilotPos = layout.pilotPositions();
    const auto& nullBins = layout.nullBins();
    const double sigma2 = 0.1;
    const std::size_t frames = 200;

    Rng rng(20261215, 300);
    CVec time(timeCount, cf64{0.0, 0.0});
    CVec grid(nSymbols * nFft, cf64{0.0, 0.0});
    double sumData = 0.0;
    double sumPilot = 0.0;
    double sumNull = 0.0;
    for (std::size_t frame = 0; frame < frames; ++frame) {
        std::fill(time.begin(), time.end(), cf64{0.0, 0.0});
        rng.addCawgn(time, sigma2);
        rx.demodulate(time, grid);
        for (std::size_t m = 0; m < nSymbols; ++m) {
            const std::size_t row = m * nFft;
            for (const int a : dataPos) {
                const auto bin = static_cast<std::size_t>(active[static_cast<std::size_t>(a)]);
                sumData += std::norm(grid[row + bin]);
            }
            for (const int a : pilotPos) {
                const auto bin = static_cast<std::size_t>(active[static_cast<std::size_t>(a)]);
                sumPilot += std::norm(grid[row + bin]);
            }
            for (const int bin : nullBins) {
                sumNull += std::norm(grid[row + static_cast<std::size_t>(bin)]);
            }
        }
    }
    const auto countData = static_cast<double>(frames * nSymbols * dataPos.size());
    const auto countPilot = static_cast<double>(frames * nSymbols * pilotPos.size());
    const auto countNull = static_cast<double>(frames * nSymbols * nullBins.size());
    EXPECT_LE(std::abs(sumData / countData - sigma2) / sigma2, 0.02);
    EXPECT_LE(std::abs(sumPilot / countPilot - sigma2) / sigma2, 0.02);
    EXPECT_LE(std::abs(sumNull / countNull - sigma2) / sigma2, 0.02);
}

TEST(Awgn, NoiseIsSplitEqually) {
    FrameLayout layout{OfdmParams{}};
    const OfdmDemodulator rx(layout);
    const auto nFft = static_cast<std::size_t>(layout.nFft());
    const auto nSymbols = static_cast<std::size_t>(layout.nSymbols());
    const auto timeCount = static_cast<std::size_t>(layout.samplesPerFrame());
    const auto& active = layout.activeBins();
    const auto& dataPos = layout.dataPositions();
    const double sigma2 = 0.1;
    const std::size_t frames = 200;

    Rng rng(20261215, 300);
    CVec time(timeCount, cf64{0.0, 0.0});
    CVec grid(nSymbols * nFft, cf64{0.0, 0.0});
    double sumRe2 = 0.0;
    double sumIm2 = 0.0;
    double sumReIm = 0.0;
    for (std::size_t frame = 0; frame < frames; ++frame) {
        std::fill(time.begin(), time.end(), cf64{0.0, 0.0});
        rng.addCawgn(time, sigma2);
        rx.demodulate(time, grid);
        for (std::size_t m = 0; m < nSymbols; ++m) {
            const std::size_t row = m * nFft;
            for (const int a : dataPos) {
                const auto bin = static_cast<std::size_t>(active[static_cast<std::size_t>(a)]);
                const cf64& w = grid[row + bin];
                sumRe2 += w.real() * w.real();
                sumIm2 += w.imag() * w.imag();
                sumReIm += w.real() * w.imag();
            }
        }
    }
    const auto count = static_cast<double>(frames * nSymbols * dataPos.size());
    const double half = sigma2 / 2.0;
    EXPECT_LE(std::abs(sumRe2 / count - half) / half, 0.02);
    EXPECT_LE(std::abs(sumIm2 / count - half) / half, 0.02);
    EXPECT_LT(std::abs(sumReIm / count), 0.01 * sigma2);
}

TEST(Awgn, NoiseDoesNotDependOnTheSignal) {
    FrameLayout layout{OfdmParams{}};
    const OfdmModulator tx(layout);
    const OfdmDemodulator rx(layout);
    const auto nFft = static_cast<std::size_t>(layout.nFft());
    const auto nSymbols = static_cast<std::size_t>(layout.nSymbols());
    const auto dataCount = static_cast<std::size_t>(layout.dataRePerFrame());
    const auto timeCount = static_cast<std::size_t>(layout.samplesPerFrame());
    const auto gridCount = nSymbols * nFft;
    const double sigma2 = 0.1;

    Bits bits(dataCount * 2, 0);
    Rng dataRng(20261215, 302);
    dataRng.bits(bits);
    const QamModulator qam(Modulation::QPSK);
    CVec data(dataCount, cf64{0.0, 0.0});
    qam.map(bits, data);
    CVec gridTx(gridCount, cf64{0.0, 0.0});
    tx.buildGrid(data, gridTx);
    CVec time(timeCount, cf64{0.0, 0.0});
    tx.modulate(gridTx, time);

    CVec zero(timeCount, cf64{0.0, 0.0});
    Rng zeroRng(20261215, 301);
    zeroRng.addCawgn(zero, sigma2);

    CVec received = time;
    Rng signalRng(20261215, 301);
    signalRng.addCawgn(received, sigma2);

    CVec gridZero(gridCount, cf64{0.0, 0.0});
    CVec gridReceived(gridCount, cf64{0.0, 0.0});
    CVec gridSent(gridCount, cf64{0.0, 0.0});
    rx.demodulate(zero, gridZero);
    rx.demodulate(received, gridReceived);
    rx.demodulate(time, gridSent);
    for (std::size_t i = 0; i < gridCount; ++i) {
        const cf64 noiseOnSignal = gridReceived[i] - gridSent[i];
        EXPECT_LT(std::abs(noiseOnSignal - gridZero[i]), 1e-12) << "index " << i;
    }
}

TEST(Awgn, EfficiencyEta) {
    const ConfigPtr cfg = loadConfig(sourcePath("configs/default.json"));
    const Derived derived = derive(*cfg);
    EXPECT_LE(std::abs(derived.efficiency - 0.8175182481751825), 1e-12);
}

TEST(Awgn, GoodputWithoutErrors) {
    const ConfigPtr cfg = loadConfig(sourcePath("configs/default.json"));
    const Derived derived = derive(*cfg);
    const FrameLayout layout(cfg->ofdm);
    ASSERT_EQ(derived.perMod.size(), 3u);
    for (const auto& perMod : derived.perMod) {
        const std::vector<FrameResult> results =
            runFrames(layout, cfg->packet, perMod.m, 0.0, 10, 20261215, 300, false);
        const LinkMetrics metrics = accumulate(results);
        expectRelative(metrics.goodputBps(derived.tFrameS), perMod.peakGoodputBps, 1e-12,
                       "goodput " + toString(perMod.m));
        expectRelative(metrics.spectralEfficiency(derived.tFrameS, derived.occupiedBwHz), perMod.peakSe, 1e-12,
                       "spectral efficiency " + toString(perMod.m));
    }
}

TEST(Awgn, SameSeedSameErrors) {
    const ConfigPtr cfg = loadConfig(sourcePath("configs/default.json"));
    const FrameLayout layout(cfg->ofdm);
    const std::vector<FrameResult> first =
        runFrames(layout, cfg->packet, Modulation::QPSK, 8.0, 5, 20261215, 250, true);
    const std::vector<FrameResult> second =
        runFrames(layout, cfg->packet, Modulation::QPSK, 8.0, 5, 20261215, 250, true);
    ASSERT_EQ(first.size(), second.size());
    for (std::size_t i = 0; i < first.size(); ++i) {
        EXPECT_EQ(first[i].bits, second[i].bits) << "frame " << i;
        EXPECT_EQ(first[i].bitErrors, second[i].bitErrors) << "frame " << i;
        EXPECT_EQ(first[i].packets, second[i].packets) << "frame " << i;
        EXPECT_EQ(first[i].packetErrors, second[i].packetErrors) << "frame " << i;
        EXPECT_EQ(first[i].crcFailures, second[i].crcFailures) << "frame " << i;
        EXPECT_EQ(first[i].goodPayloadBits, second[i].goodPayloadBits) << "frame " << i;
    }
    EXPECT_GT(accumulate(first).bitErrors, 0);
}

TEST(Awgn, BerQpsk8dB) {
    const ConfigPtr cfg = loadConfig(sourcePath("configs/default.json"));
    const double ber = runBer(*cfg, Modulation::QPSK, 8.0, 201);
    EXPECT_GE(ber, 5.08e-3);
    EXPECT_LE(ber, 7.05e-3);
}

TEST(Awgn, BerQam16At15dB) {
    const ConfigPtr cfg = loadConfig(sourcePath("configs/default.json"));
    const double ber = runBer(*cfg, Modulation::QAM16, 15.0, 202);
    EXPECT_GE(ber, 3.78e-3);
    EXPECT_LE(ber, 5.24e-3);
}

TEST(Awgn, BerQam64At21dB) {
    const ConfigPtr cfg = loadConfig(sourcePath("configs/default.json"));
    const double ber = runBer(*cfg, Modulation::QAM64, 21.0, 203);
    EXPECT_GE(ber, 3.57e-3);
    EXPECT_LE(ber, 4.88e-3);
}

TEST(Awgn, GoldenData) {
    json j;
    {
        std::ifstream in(sourcePath("tests/golden/awgn.json"));
        ASSERT_TRUE(in.good());
        in >> j;
    }

    std::size_t variancesChecked = 0;
    for (const auto& entry : j.at("variances")) {
        ++variancesChecked;
        expectRelative(conv::noiseVarianceFromSnrDb(entry.at("snr_db").get<double>()),
                       entry.at("variance").get<double>(), 1e-9, "variance");
    }
    EXPECT_GT(variancesChecked, 0u);

    std::size_t noisesChecked = 0;
    for (const auto& entry : j.at("noise")) {
        ++noisesChecked;
        const std::string name = entry.at("name").get<std::string>();
        const auto skipBits = static_cast<std::size_t>(entry.at("skip_bits").get<int>());
        const auto count = static_cast<std::size_t>(entry.at("count").get<int>());
        Bits skip(skipBits, 0);
        Rng rng(entry.at("seed").get<std::uint64_t>(), entry.at("stream").get<std::uint64_t>());
        rng.bits(skip);
        CVec noise(count, cf64{0.0, 0.0});
        rng.addCawgn(noise, entry.at("variance").get<double>());
        const auto& expected = entry.at("samples");
        ASSERT_EQ(expected.size(), noise.size()) << name;
        double maxError = 0.0;
        double maxValue = 0.0;
        for (std::size_t i = 0; i < noise.size(); ++i) {
            const auto& pair = expected.at(i);
            ASSERT_EQ(pair.size(), 2u) << name << " index " << i;
            const cf64 want{pair.at(0).get<double>(), pair.at(1).get<double>()};
            maxError = std::max(maxError, std::abs(noise[i] - want));
            maxValue = std::max(maxValue, std::abs(want.real()));
            maxValue = std::max(maxValue, std::abs(want.imag()));
        }
        ASSERT_GT(maxValue, 0.0) << name;
        EXPECT_LT(maxError / maxValue, 1e-9) << name << " maxError=" << maxError;
    }
    EXPECT_GT(noisesChecked, 0u);

    std::size_t overheadChecked = 0;
    for (const auto& entry : j.at("overhead")) {
        ++overheadChecked;
        const std::string name = entry.at("name").get<std::string>();
        SimConfig cfg;
        cfg.ofdm.nFft = entry.at("n_fft").get<int>();
        cfg.ofdm.nActiveSubcarriers = entry.at("n_active").get<int>();
        cfg.ofdm.nCp = entry.at("n_cp").get<int>();
        cfg.ofdm.nSymbolsPerFrame = entry.at("n_symbols").get<int>();
        cfg.ofdm.pilotSpacing = entry.at("pilot_spacing").get<int>();
        cfg.ofdm.subcarrierSpacingHz = entry.at("spacing_hz").get<double>();
        cfg.packet.payloadBitsPerPacket = entry.at("payload_bits").get<int>();
        const Derived derived = derive(cfg);
        expectRelative(derived.efficiency, entry.at("efficiency").get<double>(), 1e-9, "efficiency " + name);
        const FrameLayout layout(cfg.ofdm);
        const auto& results = entry.at("results");
        for (const auto& expected : results) {
            const Modulation modulation = static_cast<Modulation>(expected.at("modulation").get<int>());
            const std::vector<FrameResult> frames =
                runFrames(layout, cfg.packet, modulation, 0.0, 10, 20261215, 300, false);
            const LinkMetrics metrics = accumulate(frames);
            expectRelative(metrics.goodputBps(derived.tFrameS), expected.at("goodput_bps").get<double>(), 1e-9,
                           name + " goodput " + toString(modulation));
            expectRelative(metrics.spectralEfficiency(derived.tFrameS, derived.occupiedBwHz),
                           expected.at("spectral_efficiency").get<double>(), 1e-9,
                           name + " spectral " + toString(modulation));
        }
    }
    EXPECT_GT(overheadChecked, 0u);

    std::size_t framesChecked = 0;
    for (const auto& entry : j.at("frames")) {
        ++framesChecked;
        const std::string name = entry.at("name").get<std::string>();
        const OfdmParams params = paramsFromGolden(entry);
        const FrameLayout layout(params);
        PacketParams packet;
        packet.payloadBitsPerPacket = entry.at("payload_bits").get<int>();
        const Modulation modulation = static_cast<Modulation>(entry.at("modulation").get<int>());
        const auto goldenFrameBits = static_cast<std::size_t>(entry.at("frame_bits").get<int>());
        ASSERT_EQ(goldenFrameBits,
                  static_cast<std::size_t>(layout.dataRePerFrame()) *
                      static_cast<std::size_t>(bitsPerSymbol(modulation)))
            << name;
        const auto frameCount = static_cast<std::size_t>(entry.at("frame_count").get<int>());
        const std::vector<FrameResult> results =
            runFrames(layout, packet, modulation, entry.at("snr_db").get<double>(), frameCount,
                      entry.at("seed").get<std::uint64_t>(), entry.at("stream").get<std::uint64_t>(), true);
        const auto& counts = entry.at("counts");
        ASSERT_EQ(results.size(), counts.size()) << name;
        for (std::size_t i = 0; i < results.size(); ++i) {
            expectCounts(results[i], counts.at(i), name + " frame " + std::to_string(i));
        }
    }
    EXPECT_GT(framesChecked, 0u);
}

}  // namespace
}  // namespace ofdm
