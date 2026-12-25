// Unit tests for the one-tap equalisers.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <limits>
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

bool relativeClose(double actual, double expected, double tolerance) {
    const double scale = std::abs(expected);
    if (scale == 0.0) return std::abs(actual) <= 1e-300;
    return std::abs(actual - expected) / scale <= tolerance;
}

struct Dataset {
    std::vector<cf64> H;
    std::vector<cf64> Y;
    std::vector<std::uint8_t> bits;
};

Dataset makeDataset(Modulation modulation, double snrDb, std::uint64_t seed,
                    std::uint64_t stream, std::size_t count) {
    const auto bitsPerSym = static_cast<std::size_t>(bitsPerSymbol(modulation));
    Dataset data;
    data.H.resize(count);
    data.Y.resize(count);
    data.bits.resize(count * bitsPerSym);
    Rng rng(seed, stream);
    rng.bits(data.bits);
    QamModulator modulator(modulation);
    std::vector<cf64> symbols(count);
    modulator.map(data.bits, symbols);
    const double scale = std::sqrt(0.5);
    for (std::size_t i = 0; i < count; ++i) {
        data.H[i] = cf64{rng.normal() * scale, rng.normal() * scale};
    }
    for (std::size_t i = 0; i < 100 && i < count; ++i) {
        data.H[i] *= 1e-8;
    }
    if (count > 100) data.H[100] = cf64{0.0, 0.0};
    const double noiseScale = std::sqrt(conv::noiseVarianceFromSnrDb(snrDb) / 2.0);
    for (std::size_t i = 0; i < count; ++i) {
        const cf64 w{rng.normal() * noiseScale, rng.normal() * noiseScale};
        data.Y[i] = data.H[i] * symbols[i] + w;
    }
    return data;
}

std::vector<std::uint8_t> decide(const IEqualizer& equalizer, const Dataset& data,
                                 Modulation modulation, double variance) {
    const std::size_t count = data.Y.size();
    std::vector<cf64> xHat(count);
    std::vector<double> postSnr(count);
    equalizer.equalize(data.Y, data.H, variance, xHat, postSnr);
    QamModulator modulator(modulation);
    std::vector<std::uint8_t> bits(count * static_cast<std::size_t>(bitsPerSymbol(modulation)));
    modulator.demapHard(xHat, bits);
    return bits;
}

TEST(ZfEqualizer, Example) {
    const cf64 H{0.3, 0.4};
    const cf64 Y{0.1, 0.3};
    const double floor = 1e-12;
    const double variance = 0.05;
    std::vector<cf64> hVec{H};
    std::vector<cf64> yVec{Y};
    std::vector<cf64> x(1);
    std::vector<double> snr(1);

    ZfEqualizer zf(floor);
    zf.equalize(yVec, hVec, variance, x, snr);
    EXPECT_LT(std::abs(x[0] - cf64{0.6, 0.2}), 1e-14);
    EXPECT_LT(std::abs(snr[0] - 5.0), 1e-14);

    MmseEqualizer mmse(false, floor);
    mmse.equalize(yVec, hVec, variance, x, snr);
    EXPECT_LT(std::abs(x[0] - cf64{0.5, 0.16666666666666666}), 1e-14);
    EXPECT_LT(std::abs(snr[0] - 5.0), 1e-14);

    MmseEqualizer unbiased(true, floor);
    unbiased.equalize(yVec, hVec, variance, x, snr);
    EXPECT_LT(std::abs(x[0] - cf64{0.6, 0.2}), 1e-14);
    EXPECT_LT(std::abs(snr[0] - 5.0), 1e-14);
}

TEST(Equalizers, ZfAndUnbiasedMmseGiveIdenticalBits) {
    constexpr std::size_t kCount = 100000;
    constexpr double kFloor = 1e-12;
    const double snrs[4] = {0.0, 10.0, 20.0, 30.0};
    const Modulation modulations[3] = {Modulation::QPSK, Modulation::QAM16, Modulation::QAM64};
    for (std::size_t m = 0; m < 3; ++m) {
        for (std::size_t s = 0; s < 4; ++s) {
            const Modulation modulation = modulations[m];
            const auto seed = static_cast<std::uint64_t>(20261226);
            const auto stream = static_cast<std::uint64_t>(100 + m * 10 + s);
            const Dataset data = makeDataset(modulation, snrs[s], seed, stream, kCount);
            const double variance = conv::noiseVarianceFromSnrDb(snrs[s]);
            ZfEqualizer zf(kFloor);
            MmseEqualizer unbiased(true, kFloor);
            const auto zfBits = decide(zf, data, modulation, variance);
            const auto unbiasedBits = decide(unbiased, data, modulation, variance);
            EXPECT_EQ(zfBits, unbiasedBits)
                << toString(modulation) << " at " << snrs[s] << " dB";
        }
    }
}

TEST(Equalizers, QpskIgnoresTheBias) {
    constexpr std::size_t kCount = 100000;
    constexpr double kFloor = 1e-12;
    const double snrs[4] = {0.0, 10.0, 20.0, 30.0};
    for (std::size_t s = 0; s < 4; ++s) {
        const auto seed = static_cast<std::uint64_t>(20261226);
        const auto stream = static_cast<std::uint64_t>(100 + s);
        const Dataset data = makeDataset(Modulation::QPSK, snrs[s], seed, stream, kCount);
        const double variance = conv::noiseVarianceFromSnrDb(snrs[s]);
        ZfEqualizer zf(kFloor);
        MmseEqualizer mmse(false, kFloor);
        const auto zfBits = decide(zf, data, Modulation::QPSK, variance);
        const auto mmseBits = decide(mmse, data, Modulation::QPSK, variance);
        EXPECT_EQ(zfBits, mmseBits) << "QPSK at " << snrs[s] << " dB";
    }
}

TEST(Equalizers, PlainMmseChangesTheDecisionsOf16QamAnd64Qam) {
    constexpr std::size_t kCount = 100000;
    constexpr double kFloor = 1e-12;
    const Modulation modulations[2] = {Modulation::QAM16, Modulation::QAM64};
    for (std::size_t m = 0; m < 2; ++m) {
        const Modulation modulation = modulations[m];
        const auto seed = static_cast<std::uint64_t>(20261226);
        const auto stream = static_cast<std::uint64_t>(130 + m);
        const Dataset data = makeDataset(modulation, 10.0, seed, stream, kCount);
        const double variance = conv::noiseVarianceFromSnrDb(10.0);
        ZfEqualizer zf(kFloor);
        MmseEqualizer mmse(false, kFloor);
        const auto zfBits = decide(zf, data, modulation, variance);
        const auto mmseBits = decide(mmse, data, modulation, variance);
        std::size_t differences = 0;
        for (std::size_t i = 0; i < zfBits.size(); ++i) {
            if (zfBits[i] != mmseBits[i]) ++differences;
        }
        EXPECT_GT(differences, 1000u) << toString(modulation);
    }
}

TEST(Equalizers, SmallChannelValuesStayFinite) {
    constexpr double kFloor = 1e-12;
    const cf64 hs[3] = {cf64{1e-8, 0.0}, cf64{0.0, 1e-8}, cf64{0.0, 0.0}};
    const double variances[3] = {0.1, 1e-13, 0.0};
    const cf64 y{0.7, -0.2};
    std::vector<cf64> hVec(1);
    std::vector<cf64> yVec{y};
    std::vector<cf64> x(1);
    std::vector<double> snr(1);
    for (const cf64 h : hs) {
        hVec[0] = h;
        for (const double variance : variances) {
            ZfEqualizer zf(kFloor);
            MmseEqualizer mmse(false, kFloor);
            MmseEqualizer unbiased(true, kFloor);
            const IEqualizer* equalizers[3] = {&zf, &mmse, &unbiased};
            for (const IEqualizer* equalizer : equalizers) {
                equalizer->equalize(yVec, hVec, variance, x, snr);
                EXPECT_TRUE(std::isfinite(x[0].real()));
                EXPECT_TRUE(std::isfinite(x[0].imag()));
                EXPECT_TRUE(std::isfinite(snr[0]));
            }
        }
    }
}

TEST(Equalizers, InvalidArgumentsThrow) {
    constexpr double kFloor = 1e-12;
    EXPECT_THROW(ZfEqualizer{0.0}, std::invalid_argument);
    EXPECT_THROW(ZfEqualizer{-1.0}, std::invalid_argument);
    EXPECT_THROW((MmseEqualizer{false, 0.0}), std::invalid_argument);
    EXPECT_THROW((MmseEqualizer{true, -1.0}), std::invalid_argument);

    std::vector<cf64> Y(3, cf64{1.0, 0.0});
    std::vector<cf64> H(3, cf64{1.0, 0.0});
    std::vector<cf64> xHat(3);
    std::vector<double> postSnr(3);
    ZfEqualizer zf(kFloor);
    MmseEqualizer mmse(false, kFloor);
    MmseEqualizer unbiased(true, kFloor);
    const IEqualizer* equalizers[3] = {&zf, &mmse, &unbiased};

    std::vector<cf64> Hshort(2, cf64{1.0, 0.0});
    std::vector<cf64> Yshort(2, cf64{1.0, 0.0});
    std::vector<cf64> xShort(2);
    std::vector<double> snrShort(2);
    for (const IEqualizer* equalizer : equalizers) {
        EXPECT_THROW(equalizer->equalize(Y, Hshort, 0.1, xHat, postSnr), std::invalid_argument);
        EXPECT_THROW(equalizer->equalize(Yshort, H, 0.1, xHat, postSnr), std::invalid_argument);
        EXPECT_THROW(equalizer->equalize(Y, H, 0.1, xShort, postSnr), std::invalid_argument);
        EXPECT_THROW(equalizer->equalize(Y, H, 0.1, xHat, snrShort), std::invalid_argument);
        EXPECT_THROW(equalizer->equalize(Y, H, -0.1, xHat, postSnr), std::invalid_argument);
        EXPECT_THROW(equalizer->equalize(Y, H, std::numeric_limits<double>::quiet_NaN(), xHat, postSnr),
                     std::invalid_argument);
        EXPECT_THROW(equalizer->equalize(Y, H, std::numeric_limits<double>::infinity(), xHat, postSnr),
                     std::invalid_argument);
    }
}

TEST(Equalizers, GoldenData) {
    json golden;
    {
        std::ifstream in(sourcePath("tests/golden/equalizers.json"));
        ASSERT_TRUE(in.good());
        in >> golden;
    }
    const double floor = golden.at("floor").get<double>();
    const auto& singles = golden.at("single_values");
    for (std::size_t i = 0; i < singles.size(); ++i) {
        const auto& entry = singles.at(i);
        const cf64 Y{entry.at("y").at(0).get<double>(), entry.at("y").at(1).get<double>()};
        const cf64 H{entry.at("h").at(0).get<double>(), entry.at("h").at(1).get<double>()};
        const double variance = entry.at("variance").get<double>();
        std::vector<cf64> yVec{Y};
        std::vector<cf64> hVec{H};
        std::vector<cf64> x(1);
        std::vector<double> snr(1);
        ZfEqualizer zf(floor);
        MmseEqualizer mmse(false, floor);
        MmseEqualizer unbiased(true, floor);
        const IEqualizer* equalizers[3] = {&zf, &mmse, &unbiased};
        const char* keys[3] = {"zf", "mmse", "mmse_unbiased"};
        for (std::size_t k = 0; k < 3; ++k) {
            equalizers[k]->equalize(yVec, hVec, variance, x, snr);
            EXPECT_TRUE(relativeClose(x[0].real(), entry.at(keys[k]).at(0).get<double>(), 1e-9))
                << "entry " << i << " " << keys[k] << " real";
            EXPECT_TRUE(relativeClose(x[0].imag(), entry.at(keys[k]).at(1).get<double>(), 1e-9))
                << "entry " << i << " " << keys[k] << " imag";
            EXPECT_TRUE(relativeClose(snr[0], entry.at("snr").get<double>(), 1e-9))
                << "entry " << i << " " << keys[k] << " snr";
        }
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
        NullBinNoiseEstimator noiseEstimator(layout);

        const auto nSymbols = static_cast<std::size_t>(layout.nSymbols());
        const auto nFft = static_cast<std::size_t>(layout.nFft());
        const auto nActive = static_cast<std::size_t>(layout.nActive());
        const auto dataCount = static_cast<std::size_t>(layout.dataRePerFrame());
        const auto timeCount = static_cast<std::size_t>(layout.samplesPerFrame());
        const auto bitsPerSym = static_cast<std::size_t>(bitsPerSymbol(modulation));
        const double noiseVariance =
            conv::noiseVarianceFromSnrDb(entry.at("snr_db").get<double>());
        const auto expectedVariances = entry.at("variance");
        ASSERT_EQ(expectedVariances.size(), entry.at("frame_count").get<std::size_t>()) << name;

        Bits txBits(dataCount * bitsPerSym);
        std::vector<cf64> dataSymbols(dataCount);
        std::vector<cf64> txGrid(nSymbols * nFft);
        std::vector<cf64> txTime(timeCount);
        std::vector<cf64> rxTime(timeCount);
        std::vector<cf64> rxGrid(nSymbols * nFft);
        std::vector<cf64> hEst(nSymbols * nActive);
        for (std::size_t frame = 0; frame < expectedVariances.size(); ++frame) {
            channel.advanceFrame(rng);
            source.fillFrame(rng, txBits);
            modulator.map(txBits, dataSymbols);
            ofdmTx.buildGrid(dataSymbols, txGrid);
            ofdmTx.modulate(txGrid, txTime);
            channel.apply(txTime, rxTime);
            rng.addCawgn(rxTime, noiseVariance);
            ofdmRx.demodulate(rxTime, rxGrid);
            estimator.estimate(rxGrid, hEst);
            const double actual = noiseEstimator.estimate(rxGrid);
            const double want = expectedVariances.at(frame).get<double>();
            EXPECT_TRUE(relativeClose(actual, want, 1e-9))
                << name << " frame " << frame << " actual=" << actual << " expected=" << want;
        }
    }
}

}  // namespace
}  // namespace ofdm
