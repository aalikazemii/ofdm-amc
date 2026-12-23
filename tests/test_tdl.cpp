// Unit tests for the fading channel TdlChannel. Spec: [CH-3], [CH-4], [CH-5], section 5 of activity 2.6.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <limits>
#include <numbers>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "ofdm/channel/pdp.hpp"
#include "ofdm/channel/tdl_channel.hpp"
#include "ofdm/core/config.hpp"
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

PowerDelayProfile profileByName(const char* name) {
    if (std::string(name) == "EXP") return exponentialPdp(5, 1.5);
    return samplePdp3gpp(name, 3.84e6);
}

PowerDelayProfile validProfile() {
    return PowerDelayProfile{{0, 1, 2}, {0.5, 0.3, 0.2}};
}

void expectRelative(double actual, double expected, double tolerance, const std::string& label) {
    ASSERT_GT(std::abs(expected), 0.0) << label;
    EXPECT_LE(std::abs(actual - expected) / std::abs(expected), tolerance)
        << label << " actual=" << actual << " expected=" << expected;
}

CVec gainsFromImpulse(const TdlChannel& channel, const PowerDelayProfile& pdp) {
    CVec impulse(static_cast<std::size_t>(channel.maxDelay()) + 1, cf64{0.0, 0.0});
    impulse[0] = cf64{1.0, 0.0};
    CVec output(impulse.size(), cf64{0.0, 0.0});
    channel.apply(impulse, output);
    CVec gains(pdp.delays.size(), cf64{0.0, 0.0});
    for (std::size_t l = 0; l < pdp.delays.size(); ++l) {
        gains[l] = output[static_cast<std::size_t>(pdp.delays[l])];
    }
    return gains;
}

cf64 expectedResponseValue(const PowerDelayProfile& pdp, const CVec& gains, std::size_t k, std::size_t n) {
    cf64 sum{0.0, 0.0};
    for (std::size_t l = 0; l < pdp.delays.size(); ++l) {
        const auto d = static_cast<std::uint64_t>(pdp.delays[l]);
        const auto rem = (static_cast<std::uint64_t>(k) * d) % static_cast<std::uint64_t>(n);
        const double angle = -2.0 * std::numbers::pi * static_cast<double>(rem) / static_cast<double>(n);
        sum += gains[l] * cf64{std::cos(angle), std::sin(angle)};
    }
    return sum;
}

CVec randomInput(Rng& rng, std::size_t count) {
    Bits bits(count * 2, 0);
    rng.bits(bits);
    CVec x(count, cf64{0.0, 0.0});
    for (std::size_t i = 0; i < count; ++i) {
        x[i] = cf64{bits[2 * i] != 0 ? 1.25 : -0.75, bits[2 * i + 1] != 0 ? 0.4 : -1.3};
    }
    return x;
}

struct ErrorTracker {
    double maxError = 0.0;
    double maxValue = 0.0;

    void add(const cf64& actual, const cf64& expected) {
        maxError = std::max(maxError, std::abs(actual - expected));
        maxValue = std::max(maxValue, std::abs(expected));
    }

    void check(const std::string& label, double tolerance = 1e-9) const {
        EXPECT_GT(maxValue, 0.0) << label;
        EXPECT_LE(maxError, tolerance * maxValue) << label << " maxError=" << maxError << " maxValue=" << maxValue;
    }
};

void expectGoldenCounts(const FrameResult& result, const json& expected, const std::string& label) {
    EXPECT_EQ(result.bits, expected.at("bits").get<std::int64_t>()) << label;
    EXPECT_EQ(result.bitErrors, expected.at("bit_errors").get<std::int64_t>()) << label;
    EXPECT_EQ(result.packets, expected.at("packets").get<std::int64_t>()) << label;
    EXPECT_EQ(result.packetErrors, expected.at("packet_errors").get<std::int64_t>()) << label;
    EXPECT_EQ(result.crcFailures, expected.at("crc_failures").get<std::int64_t>()) << label;
    EXPECT_EQ(result.goodPayloadBits, expected.at("good_payload_bits").get<std::int64_t>()) << label;
}

void divideDataByChannel(const FrameLayout& layout, std::span<cf64> data, std::span<const cf64> H) {
    const auto& active = layout.activeBins();
    const auto& dataPos = layout.dataPositions();
    const auto perSymbol = static_cast<std::size_t>(layout.dataRePerSymbol());
    for (std::size_t j = 0; j < data.size(); ++j) {
        const std::size_t dpos = j % perSymbol;
        const int logical = dataPos[dpos];
        const int bin = active[static_cast<std::size_t>(logical)];
        data[j] /= H[static_cast<std::size_t>(bin)];
    }
}

TEST(TdlChannel, ImpulseResponse) {
    for (const char* name : {"EPA", "EVA"}) {
        const PowerDelayProfile pdp = profileByName(name);
        TdlChannel channel(pdp, 0.5);
        Rng rng(20261215, 400);
        channel.advanceFrame(rng);
        CVec impulse(static_cast<std::size_t>(channel.maxDelay()) + 1, cf64{0.0, 0.0});
        impulse[0] = cf64{1.0, 0.0};
        CVec output(impulse.size(), cf64{0.0, 0.0});
        channel.apply(impulse, output);
        for (std::size_t n = 0; n < output.size(); ++n) {
            const bool isDelay = std::find(pdp.delays.begin(), pdp.delays.end(), static_cast<int>(n)) !=
                                 pdp.delays.end();
            if (isDelay) {
                EXPECT_GT(std::abs(output[n]), 1e-12) << name << " sample " << n;
            } else {
                EXPECT_EQ(output[n], (cf64{0.0, 0.0})) << name << " sample " << n;
            }
        }
    }
}

TEST(TdlChannel, ApplyIsASumOfDelayedCopies) {
    const PowerDelayProfile pdp = profileByName("EVA");
    TdlChannel channel(pdp, 0.3);
    Rng rng(20261215, 401);
    channel.advanceFrame(rng);
    const CVec gains = gainsFromImpulse(channel, pdp);
    const CVec x = randomInput(rng, 73);
    CVec y(x.size(), cf64{0.0, 0.0});
    channel.apply(x, y);

    CVec expected(x.size(), cf64{0.0, 0.0});
    for (std::size_t l = 0; l < pdp.delays.size(); ++l) {
        const auto d = static_cast<std::size_t>(pdp.delays[l]);
        for (std::size_t n = d; n < x.size(); ++n) {
            expected[n] += gains[l] * x[n - d];
        }
    }
    double maxError = 0.0;
    double maxExpected = 0.0;
    for (std::size_t n = 0; n < x.size(); ++n) {
        maxError = std::max(maxError, std::abs(y[n] - expected[n]));
        maxExpected = std::max(maxExpected, std::abs(expected[n]));
    }
    EXPECT_GT(maxExpected, 0.0);
    EXPECT_LT(maxError, 1e-12);
}

TEST(TdlChannel, EachFrameStartsEmpty) {
    const PowerDelayProfile pdp = profileByName("EVA");
    TdlChannel channel(pdp, 0.5);
    Rng rng(20261215, 402);
    channel.advanceFrame(rng);
    const CVec x = randomInput(rng, 91);
    CVec first(x.size(), cf64{99.0, -99.0});
    CVec second(x.size(), cf64{-11.0, 7.0});
    channel.apply(x, first);
    channel.apply(x, second);
    for (std::size_t n = 0; n < x.size(); ++n) EXPECT_EQ(first[n], second[n]) << "sample " << n;
}

TEST(TdlChannel, FrequencyResponse) {
    const PowerDelayProfile pdp = profileByName("EVA");
    TdlChannel channel(pdp, 0.6);
    Rng rng(20261215, 403);
    channel.advanceFrame(rng);
    const CVec gains = gainsFromImpulse(channel, pdp);

    for (const std::size_t n : {std::size_t{256}, std::size_t{64}}) {
        CVec H(n, cf64{0.0, 0.0});
        channel.frequencyResponse(H);
        double maxError = 0.0;
        double maxExpected = 0.0;
        for (std::size_t k = 0; k < n; ++k) {
            const cf64 want = expectedResponseValue(pdp, gains, k, n);
            maxError = std::max(maxError, std::abs(H[k] - want));
            maxExpected = std::max(maxExpected, std::abs(want));
        }
        EXPECT_GT(maxExpected, 0.0) << "N=" << n;
        EXPECT_LT(maxError, 1e-12) << "N=" << n;
    }
}

TEST(TdlChannel, ReceivedGridIsHTimesX) {
    const FrameLayout layout{OfdmParams{}};
    const OfdmModulator tx(layout);
    const OfdmDemodulator rx(layout);
    const auto nFft = static_cast<std::size_t>(layout.nFft());
    const auto nSymbols = static_cast<std::size_t>(layout.nSymbols());
    const auto dataCount = static_cast<std::size_t>(layout.dataRePerFrame());
    const auto gridCount = nSymbols * nFft;
    const auto timeCount = static_cast<std::size_t>(layout.samplesPerFrame());
    const auto frameBits = dataCount * static_cast<std::size_t>(bitsPerSymbol(Modulation::QPSK));

    for (const char* name : {"EPA", "EVA", "EXP"}) {
        const PowerDelayProfile pdp = profileByName(name);
        TdlChannel channel(pdp, 0.8);
        Rng channelRng(20261215, 404);
        channel.advanceFrame(channelRng);

        Rng dataRng(20261215, 405);
        Bits bits(frameBits, 0);
        dataRng.bits(bits);
        CVec dataTx(dataCount, cf64{0.0, 0.0});
        CVec gridTx(gridCount, cf64{0.0, 0.0});
        CVec gridRx(gridCount, cf64{0.0, 0.0});
        CVec time(timeCount, cf64{0.0, 0.0});
        CVec received(timeCount, cf64{0.0, 0.0});
        const QamModulator qam(Modulation::QPSK);
        qam.map(bits, dataTx);
        tx.buildGrid(dataTx, gridTx);
        tx.modulate(gridTx, time);
        channel.apply(time, received);
        rx.demodulate(received, gridRx);

        CVec H(nFft, cf64{0.0, 0.0});
        channel.frequencyResponse(H);
        double maxError = 0.0;
        double maxReceived = 0.0;
        for (std::size_t m = 0; m < nSymbols; ++m) {
            const std::size_t row = m * nFft;
            for (std::size_t k = 0; k < nFft; ++k) {
                const cf64 want = H[k] * gridTx[row + k];
                maxError = std::max(maxError, std::abs(gridRx[row + k] - want));
                maxReceived = std::max(maxReceived, std::abs(gridRx[row + k]));
            }
        }
        EXPECT_GT(maxReceived, 0.0) << name;
        EXPECT_LT(maxError, 1e-10) << name;
    }
}

TEST(TdlChannel, MaxDelay) {
    const TdlChannel epa(samplePdp3gpp("EPA", 3.84e6), 0.5);
    const TdlChannel eva(samplePdp3gpp("EVA", 3.84e6), 0.5);
    EXPECT_EQ(epa.maxDelay(), 2);
    EXPECT_EQ(eva.maxDelay(), 10);
}

TEST(TdlChannel, SameNumbersForEveryRho) {
    const PowerDelayProfile pdp = samplePdp3gpp("EPA", 3.84e6);
    const double rhos[] = {0.0, 0.5, 1.0};
    std::vector<TdlChannel> channels;
    for (const double rho : rhos) channels.emplace_back(pdp, rho);
    Rng rng0(20261215, 406);
    Rng rng1(20261215, 406);
    Rng rng2(20261215, 406);
    Rng* rngs[] = {&rng0, &rng1, &rng2};
    for (int frame = 0; frame < 3; ++frame) {
        for (std::size_t i = 0; i < channels.size(); ++i) channels[i].advanceFrame(*rngs[i]);
    }
    Bits b0(512, 0);
    Bits b1(512, 0);
    Bits b2(512, 0);
    rng0.bits(b0);
    rng1.bits(b1);
    rng2.bits(b2);
    EXPECT_EQ(b0, b1);
    EXPECT_EQ(b1, b2);
}

TEST(TdlChannel, RhoOneKeepsTheGains) {
    const PowerDelayProfile pdp = samplePdp3gpp("EVA", 3.84e6);
    TdlChannel channel(pdp, 1.0);
    Rng rng(20261215, 407);
    channel.advanceFrame(rng);
    const CVec first = gainsFromImpulse(channel, pdp);
    double maxMagnitude = 0.0;
    for (const cf64& g : first) maxMagnitude = std::max(maxMagnitude, std::abs(g));
    EXPECT_GT(maxMagnitude, 0.0);
    for (int frame = 0; frame < 10; ++frame) {
        channel.advanceFrame(rng);
        const CVec now = gainsFromImpulse(channel, pdp);
        for (std::size_t l = 0; l < first.size(); ++l) EXPECT_EQ(now[l], first[l]) << "frame " << frame;
    }
}

TEST(TdlChannel, UseBeforeFirstFrameThrows) {
    const TdlChannel channel(validProfile(), 0.5);
    CVec x(8, cf64{1.0, 0.0});
    CVec y(8, cf64{0.0, 0.0});
    CVec H(16, cf64{0.0, 0.0});
    EXPECT_THROW(channel.apply(x, y), std::logic_error);
    EXPECT_THROW(channel.frequencyResponse(H), std::logic_error);
}

TEST(TdlChannel, InvalidArgumentsThrow) {
    const auto reject = [](const PowerDelayProfile& p, double rho) {
        EXPECT_THROW(TdlChannel(p, rho), std::invalid_argument);
    };
    reject(PowerDelayProfile{}, 0.5);
    reject(PowerDelayProfile{{0, 1, 2}, {0.5, 0.5}}, 0.5);
    reject(PowerDelayProfile{{-1, 2}, {0.5, 0.5}}, 0.5);
    reject(PowerDelayProfile{{0, 1, 1}, {0.5, 0.25, 0.25}}, 0.5);
    reject(PowerDelayProfile{{0, 3, 2}, {0.5, 0.25, 0.25}}, 0.5);
    reject(PowerDelayProfile{{0, 1}, {1.5, -0.5}}, 0.5);
    reject(PowerDelayProfile{{0, 1}, {0.5, 0.4}}, 0.5);
    reject(PowerDelayProfile{{0, 1}, {0.5, 0.5 + 1e-7}}, 0.5);

    const PowerDelayProfile valid = validProfile();
    reject(valid, std::numeric_limits<double>::quiet_NaN());
    reject(valid, -1.0001);
    reject(valid, 1.0001);
    reject(valid, std::numeric_limits<double>::infinity());
    EXPECT_NO_THROW(TdlChannel(valid, -1.0));
    EXPECT_NO_THROW(TdlChannel(valid, 1.0));

    TdlChannel channel(valid, 0.5);
    Rng rng(20261215, 408);
    channel.advanceFrame(rng);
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

TEST(TdlChannel, GoldenData) {
    json golden;
    {
        std::ifstream in(sourcePath("tests/golden/channel.json"));
        ASSERT_TRUE(in.good());
        in >> golden;
    }

    std::size_t profilesChecked = 0;
    for (const auto& entry : golden.at("profiles")) {
        ++profilesChecked;
        const std::string name = entry.at("name").get<std::string>();
        const PowerDelayProfile pdp = profileByName(name.c_str());
        const auto& expectedDelays = entry.at("delays");
        const auto& expectedPowers = entry.at("powers");
        ASSERT_EQ(pdp.delays.size(), expectedDelays.size()) << name;
        ASSERT_EQ(pdp.powers.size(), expectedPowers.size()) << name;
        for (std::size_t i = 0; i < pdp.delays.size(); ++i) {
            EXPECT_EQ(pdp.delays[i], expectedDelays.at(i).get<int>()) << name << " delay " << i;
            expectRelative(pdp.powers[i], expectedPowers.at(i).get<double>(), 1e-9,
                           name + " power " + std::to_string(i));
        }
    }
    EXPECT_GT(profilesChecked, 0u);

    std::size_t correlationsChecked = 0;
    for (const auto& entry : golden.at("correlations")) {
        ++correlationsChecked;
        const double doppler = entry.at("doppler_hz").get<double>();
        const double frameTime = entry.at("frame_time_s").get<double>();
        expectRelative(rhoFromDoppler(doppler, frameTime), entry.at("rho").get<double>(), 1e-9,
                       "correlation " + std::to_string(doppler));
    }
    EXPECT_GT(correlationsChecked, 0u);

    std::size_t casesChecked = 0;
    for (const auto& entry : golden.at("cases")) {
        ++casesChecked;
        const std::string name = entry.at("name").get<std::string>();
        const PowerDelayProfile pdp = profileByName(entry.at("profile").get<std::string>().c_str());
        const double rho = entry.at("rho").get<double>();

        OfdmParams ofdm;
        ofdm.nFft = entry.at("n_fft").get<int>();
        ofdm.nActiveSubcarriers = entry.at("n_active").get<int>();
        ofdm.nCp = entry.at("n_cp").get<int>();
        ofdm.nSymbolsPerFrame = entry.at("n_symbols").get<int>();
        ofdm.pilotSpacing = entry.at("pilot_spacing").get<int>();
        const FrameLayout layout(ofdm);
        PacketParams packet;
        packet.payloadBitsPerPacket = entry.at("payload_bits").get<int>();
        const Modulation modulation = static_cast<Modulation>(entry.at("modulation").get<int>());
        const auto seed = entry.at("seed").get<std::uint64_t>();
        const auto stream = entry.at("stream").get<std::uint64_t>();
        const auto frameCount = entry.at("frame_count").get<int>();
        ASSERT_GT(frameCount, 0) << name;

        const auto nFft = static_cast<std::size_t>(layout.nFft());
        const auto nSymbols = static_cast<std::size_t>(layout.nSymbols());
        const auto dataCount = static_cast<std::size_t>(layout.dataRePerFrame());
        const auto frameBits = dataCount * static_cast<std::size_t>(bitsPerSymbol(modulation));
        ASSERT_EQ(static_cast<std::size_t>(entry.at("frame_bits").get<int>()), frameBits) << name;
        const auto gridCount = nSymbols * nFft;
        const auto timeCount = static_cast<std::size_t>(layout.samplesPerFrame());

        TdlChannel channel(pdp, rho);
        const OfdmModulator tx(layout);
        const OfdmDemodulator rx(layout);
        const BitSource source(packet);
        const QamModulator qam(modulation);
        Rng rng(seed, stream);

        Bits sent(frameBits, 0);
        Bits decided(frameBits, 0);
        CVec dataTx(dataCount, cf64{0.0, 0.0});
        CVec dataRx(dataCount, cf64{0.0, 0.0});
        CVec gridTx(gridCount, cf64{0.0, 0.0});
        CVec gridRx(gridCount, cf64{0.0, 0.0});
        CVec time(timeCount, cf64{0.0, 0.0});
        CVec received(timeCount, cf64{0.0, 0.0});

        FrameResult lastResult;
        ErrorTracker gainTracker;
        const auto& expectedGains = entry.at("gains");
        ASSERT_EQ(expectedGains.size(), static_cast<std::size_t>(frameCount)) << name;
        for (int frame = 0; frame < frameCount; ++frame) {
            channel.advanceFrame(rng);
            const CVec gains = gainsFromImpulse(channel, pdp);
            const auto& expectedFrameGains = expectedGains.at(static_cast<std::size_t>(frame));
            ASSERT_EQ(expectedFrameGains.size(), gains.size()) << name << " frame " << frame;
            for (std::size_t l = 0; l < gains.size(); ++l) {
                const auto& pair = expectedFrameGains.at(l);
                ASSERT_EQ(pair.size(), 2u) << name << " frame " << frame << " path " << l;
                const cf64 want{pair.at(0).get<double>(), pair.at(1).get<double>()};
                gainTracker.add(gains[l], want);
            }

            source.fillFrame(rng, sent);
            qam.map(sent, dataTx);
            tx.buildGrid(dataTx, gridTx);
            tx.modulate(gridTx, time);
            channel.apply(time, received);

            if (frame == frameCount - 1) {
                CVec H(nFft, cf64{0.0, 0.0});
                channel.frequencyResponse(H);
                ErrorTracker responseTracker;
                const auto& expectedResponse = entry.at("response");
                ASSERT_EQ(expectedResponse.size(), nFft) << name;
                for (std::size_t k = 0; k < nFft; ++k) {
                    const auto& pair = expectedResponse.at(k);
                    ASSERT_EQ(pair.size(), 2u) << name << " bin " << k;
                    const cf64 want{pair.at(0).get<double>(), pair.at(1).get<double>()};
                    responseTracker.add(H[k], want);
                }
                responseTracker.check(name + " response");

                rx.demodulate(received, gridRx);
                extractData(layout, gridRx, dataRx);
                divideDataByChannel(layout, dataRx, H);
                qam.demapHard(dataRx, decided);
                lastResult = source.countErrors(sent, decided, modulation);
            }
        }
        gainTracker.check(name + " gains");
        expectGoldenCounts(lastResult, entry.at("counts"), name);
    }
    EXPECT_GT(casesChecked, 0u);
}

void sampleGains(const TdlChannel& channel, const PowerDelayProfile& pdp, std::span<const cf64> impulse,
                 std::span<cf64> output, std::span<cf64> gains) {
    channel.apply(impulse, output);
    for (std::size_t l = 0; l < pdp.delays.size(); ++l) {
        gains[l] = output[static_cast<std::size_t>(pdp.delays[l])];
    }
}

LinkMetrics runFadingLoopback(const FrameLayout& layout, const PacketParams& packet, const PowerDelayProfile& pdp,
                              double rho, Modulation modulation, std::size_t frameCount, std::uint64_t seed,
                              std::uint64_t stream) {
    TdlChannel channel(pdp, rho);
    const OfdmModulator tx(layout);
    const OfdmDemodulator rx(layout);
    const BitSource source(packet);
    const QamModulator qam(modulation);
    Rng rng(seed, stream);

    const auto nFft = static_cast<std::size_t>(layout.nFft());
    const auto nSymbols = static_cast<std::size_t>(layout.nSymbols());
    const auto dataCount = static_cast<std::size_t>(layout.dataRePerFrame());
    const auto frameBits = dataCount * static_cast<std::size_t>(bitsPerSymbol(modulation));
    const auto gridCount = nSymbols * nFft;
    const auto timeCount = static_cast<std::size_t>(layout.samplesPerFrame());

    Bits sent(frameBits, 0);
    Bits decided(frameBits, 0);
    CVec dataTx(dataCount, cf64{0.0, 0.0});
    CVec dataRx(dataCount, cf64{0.0, 0.0});
    CVec gridTx(gridCount, cf64{0.0, 0.0});
    CVec gridRx(gridCount, cf64{0.0, 0.0});
    CVec time(timeCount, cf64{0.0, 0.0});
    CVec received(timeCount, cf64{0.0, 0.0});
    CVec H(nFft, cf64{0.0, 0.0});

    LinkMetrics metrics;
    for (std::size_t frame = 0; frame < frameCount; ++frame) {
        channel.advanceFrame(rng);
        source.fillFrame(rng, sent);
        qam.map(sent, dataTx);
        tx.buildGrid(dataTx, gridTx);
        tx.modulate(gridTx, time);
        channel.apply(time, received);
        rx.demodulate(received, gridRx);
        extractData(layout, gridRx, dataRx);
        channel.frequencyResponse(H);
        divideDataByChannel(layout, dataRx, H);
        qam.demapHard(dataRx, decided);
        metrics.add(source.countErrors(sent, decided, modulation));
    }
    return metrics;
}

TEST(TdlChannel, AverageGain) {
    const PowerDelayProfile profiles[] = {profileByName("EPA"), profileByName("EVA")};
    const std::uint64_t streams[] = {200, 201};
    const char* names[] = {"EPA", "EVA"};
    constexpr std::size_t kFrames = 100000;
    constexpr std::size_t kN = 16;
    for (std::size_t p = 0; p < 2; ++p) {
        TdlChannel channel(profiles[p], 0.0);
        Rng rng(20261215, streams[p]);
        CVec H(kN, cf64{0.0, 0.0});
        std::vector<double> sum(kN, 0.0);
        for (std::size_t frame = 0; frame < kFrames; ++frame) {
            channel.advanceFrame(rng);
            channel.frequencyResponse(H);
            for (std::size_t k = 0; k < kN; ++k) sum[k] += std::norm(H[k]);
        }
        for (std::size_t k = 0; k < kN; ++k) {
            const double average = sum[k] / static_cast<double>(kFrames);
            EXPECT_LE(std::abs(average - 1.0), 0.02) << names[p] << " bin " << k << " average=" << average;
        }
    }
}

TEST(TdlChannel, PathPowers) {
    const PowerDelayProfile profiles[] = {profileByName("EPA"), profileByName("EVA")};
    const std::uint64_t streams[] = {200, 201};
    const char* names[] = {"EPA", "EVA"};
    constexpr std::size_t kFrames = 100000;
    for (std::size_t p = 0; p < 2; ++p) {
        const PowerDelayProfile& pdp = profiles[p];
        TdlChannel channel(pdp, 0.0);
        Rng rng(20261215, streams[p]);
        CVec impulse(static_cast<std::size_t>(channel.maxDelay()) + 1, cf64{0.0, 0.0});
        impulse[0] = cf64{1.0, 0.0};
        CVec output(impulse.size(), cf64{0.0, 0.0});
        CVec gains(pdp.delays.size(), cf64{0.0, 0.0});
        std::vector<double> sum(pdp.delays.size(), 0.0);
        for (std::size_t frame = 0; frame < kFrames; ++frame) {
            channel.advanceFrame(rng);
            sampleGains(channel, pdp, impulse, output, gains);
            for (std::size_t l = 0; l < gains.size(); ++l) sum[l] += std::norm(gains[l]);
        }
        for (std::size_t l = 0; l < gains.size(); ++l) {
            const double average = sum[l] / static_cast<double>(kFrames);
            EXPECT_LE(std::abs(average - pdp.powers[l]) / pdp.powers[l], 0.05)
                << names[p] << " tap " << l << " average=" << average << " expected=" << pdp.powers[l];
        }
    }
}

TEST(TdlChannel, FirstFrameHasFullPower) {
    const PowerDelayProfile pdp = profileByName("EPA");
    Rng rng(20261215, 202);
    CVec impulse(static_cast<std::size_t>(pdp.maxDelay()) + 1, cf64{0.0, 0.0});
    impulse[0] = cf64{1.0, 0.0};
    CVec output(impulse.size(), cf64{0.0, 0.0});
    CVec gains(pdp.delays.size(), cf64{0.0, 0.0});
    constexpr std::size_t kObjects = 50000;
    double totalPower = 0.0;
    for (std::size_t i = 0; i < kObjects; ++i) {
        TdlChannel channel(pdp, 0.5);
        channel.advanceFrame(rng);
        sampleGains(channel, pdp, impulse, output, gains);
        for (const cf64& g : gains) totalPower += std::norm(g);
    }
    const double average = totalPower / static_cast<double>(kObjects);
    EXPECT_LE(std::abs(average - 1.0), 0.02) << "average=" << average;
}

TEST(TdlChannel, PowerStaysConstant) {
    const PowerDelayProfile pdp = profileByName("EPA");
    TdlChannel channel(pdp, 0.5);
    Rng rng(20261215, 203);
    CVec impulse(static_cast<std::size_t>(channel.maxDelay()) + 1, cf64{0.0, 0.0});
    impulse[0] = cf64{1.0, 0.0};
    CVec output(impulse.size(), cf64{0.0, 0.0});
    CVec gains(pdp.delays.size(), cf64{0.0, 0.0});
    constexpr std::size_t kFrames = 100000;
    double totalPower = 0.0;
    for (std::size_t frame = 0; frame < kFrames; ++frame) {
        channel.advanceFrame(rng);
        sampleGains(channel, pdp, impulse, output, gains);
        for (const cf64& g : gains) totalPower += std::norm(g);
    }
    const double average = totalPower / static_cast<double>(kFrames);
    EXPECT_LE(std::abs(average - 1.0), 0.03) << "average=" << average;
}

TEST(TdlChannel, Correlation) {
    const PowerDelayProfile pdp = profileByName("EPA");
    const SimConfig defaults;
    const Derived derived = derive(defaults);
    const double dopplers[] = {5.0, 70.0, 300.0};
    const std::uint64_t streams[] = {210, 211, 212};
    constexpr std::size_t kFrames = 100000;
    for (std::size_t d = 0; d < 3; ++d) {
        const double rho = rhoFromDoppler(dopplers[d], derived.tFrameS);
        TdlChannel channel(pdp, rho);
        Rng rng(20261215, streams[d]);
        CVec impulse(static_cast<std::size_t>(channel.maxDelay()) + 1, cf64{0.0, 0.0});
        impulse[0] = cf64{1.0, 0.0};
        CVec output(impulse.size(), cf64{0.0, 0.0});
        CVec previous(pdp.delays.size(), cf64{0.0, 0.0});
        CVec current(pdp.delays.size(), cf64{0.0, 0.0});
        channel.advanceFrame(rng);
        sampleGains(channel, pdp, impulse, output, previous);
        double numerator = 0.0;
        double denominator = 0.0;
        for (std::size_t frame = 1; frame < kFrames; ++frame) {
            channel.advanceFrame(rng);
            sampleGains(channel, pdp, impulse, output, current);
            for (std::size_t l = 0; l < current.size(); ++l) {
                numerator += std::real(current[l] * std::conj(previous[l]));
                denominator += std::norm(previous[l]);
                previous[l] = current[l];
            }
        }
        const double measured = numerator / denominator;
        EXPECT_LE(std::abs(measured - rho), 0.02)
            << "doppler=" << dopplers[d] << " rho=" << rho << " measured=" << measured;
    }
}

TEST(FadingLoopback, Epa) {
    const ConfigPtr cfg = loadConfig(sourcePath("configs/default.json"));
    const Derived derived = derive(*cfg);
    const FrameLayout layout(cfg->ofdm);
    const PowerDelayProfile pdp = profileByName("EPA");
    const double rho = rhoFromDoppler(70.0, derived.tFrameS);
    const Modulation modulations[] = {Modulation::QPSK, Modulation::QAM16, Modulation::QAM64};
    for (std::size_t i = 0; i < 3; ++i) {
        const LinkMetrics metrics =
            runFadingLoopback(layout, cfg->packet, pdp, rho, modulations[i], 1000, 20261215, 500 + i);
        EXPECT_GT(metrics.bits, 0);
        EXPECT_EQ(metrics.bitErrors, 0) << toString(modulations[i]);
        EXPECT_EQ(metrics.packetErrors, 0) << toString(modulations[i]);
    }
}

TEST(FadingLoopback, Eva) {
    const ConfigPtr cfg = loadConfig(sourcePath("configs/default.json"));
    const Derived derived = derive(*cfg);
    const FrameLayout layout(cfg->ofdm);
    const PowerDelayProfile pdp = profileByName("EVA");
    const double rho = rhoFromDoppler(70.0, derived.tFrameS);
    const Modulation modulations[] = {Modulation::QPSK, Modulation::QAM16, Modulation::QAM64};
    for (std::size_t i = 0; i < 3; ++i) {
        const LinkMetrics metrics =
            runFadingLoopback(layout, cfg->packet, pdp, rho, modulations[i], 1000, 20261215, 510 + i);
        EXPECT_GT(metrics.bits, 0);
        EXPECT_EQ(metrics.bitErrors, 0) << toString(modulations[i]);
        EXPECT_EQ(metrics.packetErrors, 0) << toString(modulations[i]);
    }
}

TEST(FadingLoopback, PrefixEqualToTheDelay) {
    OfdmParams ofdm;
    ofdm.nCp = 10;
    const FrameLayout layout(ofdm);
    const PacketParams packet;
    const PowerDelayProfile pdp = profileByName("EVA");
    const SimConfig defaults;
    const double rho = rhoFromDoppler(70.0, derive(defaults).tFrameS);
    const LinkMetrics metrics =
        runFadingLoopback(layout, packet, pdp, rho, Modulation::QAM64, 1000, 20261215, 520);
    EXPECT_GT(metrics.bits, 0);
    EXPECT_EQ(metrics.bitErrors, 0);
}

TEST(FadingLoopback, PrefixTooShort) {
    OfdmParams ofdm;
    ofdm.nCp = 4;
    const FrameLayout layout(ofdm);
    const PacketParams packet;
    const PowerDelayProfile pdp = profileByName("EVA");
    const LinkMetrics metrics =
        runFadingLoopback(layout, packet, pdp, 0.0, Modulation::QAM64, 1000, 20261215, 600);
    EXPECT_GT(metrics.bits, 0);
    const double ber = metrics.ber();
    EXPECT_GE(ber, 1e-3) << "BER=" << ber;
    EXPECT_LE(ber, 1e-2) << "BER=" << ber;
}

}  // namespace
}  // namespace ofdm
