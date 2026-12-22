// Unit tests for Gray-mapped QAM. Spec: C4, C6, [MAP-1], [MAP-2], section 5 of activity 2.2.
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <initializer_list>
#include <limits>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include "ofdm/core/config.hpp"
#include "ofdm/core/conventions.hpp"
#include "ofdm/core/rng.hpp"
#include "ofdm/phy/bit_source.hpp"
#include "ofdm/phy/qam_modulator.hpp"

namespace ofdm {
namespace {

using json = nlohmann::json;

struct ModCase {
    Modulation modulation;
    int bitsPerSymbol;
};

constexpr ModCase kModCases[] = {
    {Modulation::QPSK, 2},
    {Modulation::QAM16, 4},
    {Modulation::QAM64, 6},
};

std::string sourcePath(const std::string& rel) { return std::string(OFDM_SOURCE_DIR) + "/" + rel; }

Bits bitsFromString(std::string_view text) {
    Bits bits;
    bits.reserve(text.size());
    for (const char c : text) bits.push_back(static_cast<std::uint8_t>(c == '1' ? 1 : 0));
    return bits;
}

std::string bitsText(std::span<const std::uint8_t> bits) {
    std::string s;
    s.reserve(bits.size());
    for (const std::uint8_t b : bits) s.push_back(b != 0 ? '1' : '0');
    return s;
}

Bits labelBits(std::size_t label, int bitCount) {
    Bits bits(static_cast<std::size_t>(bitCount), 0);
    for (int i = 0; i < bitCount; ++i) {
        const int shift = bitCount - 1 - i;
        bits[static_cast<std::size_t>(i)] =
            static_cast<std::uint8_t>((static_cast<unsigned>(label) >> static_cast<unsigned>(shift)) & 1u);
    }
    return bits;
}

void expectRelative(double actual, double expected, double tolerance, const std::string& context) {
    EXPECT_LE(std::abs(actual - expected), tolerance * std::abs(expected))
        << context << " actual=" << actual << " expected=" << expected;
}

struct LevelRow {
    std::string_view bits;
    int level;
};

void checkAxisLevels(Modulation modulation, std::initializer_list<LevelRow> rows) {
    const QamModulator qam(modulation);
    const int k = qam.bitsPerSymbol();
    const auto axisBits = static_cast<std::size_t>(k / 2);
    const std::string zeros(axisBits, '0');
    const double sqrtE0 = std::sqrt(conv::qamEnergy(order(modulation)));
    const auto levels = static_cast<int>(std::size_t{1} << axisBits);
    const double lowest = static_cast<double>(-(levels - 1)) / sqrtE0;

    for (const LevelRow& row : rows) {
        const double expected = static_cast<double>(row.level) / sqrtE0;
        const std::string axis(row.bits);
        const Bits realBits = bitsFromString(axis + zeros);
        const Bits imagBits = bitsFromString(zeros + axis);

        std::vector<cf64> realSym(1);
        qam.map(realBits, realSym);
        EXPECT_NEAR(realSym[0].real(), expected, 1e-15) << "axis bits=" << row.bits;
        EXPECT_NEAR(realSym[0].imag(), lowest, 1e-15) << "axis bits=" << row.bits;

        std::vector<cf64> imagSym(1);
        qam.map(imagBits, imagSym);
        EXPECT_NEAR(imagSym[0].real(), lowest, 1e-15) << "axis bits=" << row.bits;
        EXPECT_NEAR(imagSym[0].imag(), expected, 1e-15) << "axis bits=" << row.bits;
    }
}

std::string positiveLevelAxisBits(Modulation modulation) {
    switch (modulation) {
        case Modulation::QPSK: return "1";
        case Modulation::QAM16: return "11";
        case Modulation::QAM64: return "110";
    }
    return "";
}

std::pair<std::string, std::string> outerAxisBits(Modulation modulation) {
    switch (modulation) {
        case Modulation::QPSK: return {"0", "1"};
        case Modulation::QAM16: return {"00", "10"};
        case Modulation::QAM64: return {"000", "100"};
    }
    return {"", ""};
}

TEST(QamModulator, Properties) {
    for (const ModCase& c : kModCases) {
        const QamModulator qam(c.modulation);
        EXPECT_EQ(qam.modulation(), c.modulation);
        EXPECT_EQ(qam.bitsPerSymbol(), c.bitsPerSymbol);
        EXPECT_EQ(qam.bitsPerSymbol(), bitsPerSymbol(c.modulation));
    }
}

TEST(QamModulator, UnitAverageEnergy) {
    for (const ModCase& c : kModCases) {
        const QamModulator qam(c.modulation);
        const int k = qam.bitsPerSymbol();
        const int M = order(c.modulation);
        Bits bits(static_cast<std::size_t>(M) * static_cast<std::size_t>(k), 0);
        for (int label = 0; label < M; ++label) {
            const Bits one = labelBits(static_cast<std::size_t>(label), k);
            std::copy(one.begin(), one.end(), bits.begin() + label * k);
        }
        std::vector<cf64> syms(static_cast<std::size_t>(M));
        qam.map(bits, syms);
        double sum = 0.0;
        for (const cf64& s : syms) sum += std::norm(s);
        EXPECT_NEAR(sum / static_cast<double>(M), 1.0, 1e-12) << toString(c.modulation);
    }
}

TEST(QamModulator, LevelTable) {
    checkAxisLevels(Modulation::QPSK, {{"0", -1}, {"1", 1}});
    checkAxisLevels(Modulation::QAM16, {{"00", -3}, {"01", -1}, {"11", 1}, {"10", 3}});
    checkAxisLevels(Modulation::QAM64, {{"000", -7},
                                        {"001", -5},
                                        {"011", -3},
                                        {"010", -1},
                                        {"110", 1},
                                        {"111", 3},
                                        {"101", 5},
                                        {"100", 7}});
}

TEST(QamModulator, Examples) {
    struct Example {
        Modulation modulation;
        const char* bits;
        double re;
        double im;
    };
    const Example examples[] = {
        {Modulation::QPSK, "01", -1.0 / std::sqrt(2.0), 1.0 / std::sqrt(2.0)},
        {Modulation::QAM16, "1011", 3.0 / std::sqrt(10.0), 1.0 / std::sqrt(10.0)},
        {Modulation::QAM64, "101100", 5.0 / std::sqrt(42.0), 7.0 / std::sqrt(42.0)},
    };
    for (const Example& e : examples) {
        const QamModulator qam(e.modulation);
        std::vector<cf64> syms(1);
        qam.map(bitsFromString(e.bits), syms);
        EXPECT_NEAR(syms[0].real(), e.re, 1e-12) << e.bits;
        EXPECT_NEAR(syms[0].imag(), e.im, 1e-12) << e.bits;
    }
}

TEST(QamModulator, GrayNeighbours) {
    for (const ModCase& c : kModCases) {
        const QamModulator qam(c.modulation);
        const int k = qam.bitsPerSymbol();
        const int M = order(c.modulation);
        Bits bits(static_cast<std::size_t>(M) * static_cast<std::size_t>(k), 0);
        for (int label = 0; label < M; ++label) {
            const Bits one = labelBits(static_cast<std::size_t>(label), k);
            std::copy(one.begin(), one.end(), bits.begin() + label * k);
        }
        std::vector<cf64> syms(static_cast<std::size_t>(M));
        qam.map(bits, syms);

        double minDistanceSq = std::numeric_limits<double>::infinity();
        for (int a = 0; a < M; ++a) {
            for (int b = a + 1; b < M; ++b) {
                const double d2 = std::norm(syms[static_cast<std::size_t>(a)] -
                                            syms[static_cast<std::size_t>(b)]);
                minDistanceSq = std::min(minDistanceSq, d2);
            }
        }

        int neighbors = 0;
        for (int a = 0; a < M; ++a) {
            for (int b = a + 1; b < M; ++b) {
                const double d2 = std::norm(syms[static_cast<std::size_t>(a)] -
                                            syms[static_cast<std::size_t>(b)]);
                if (std::abs(d2 - minDistanceSq) <= 1e-12 * minDistanceSq) {
                    ++neighbors;
                    const unsigned diff = static_cast<unsigned>(a ^ b);
                    EXPECT_EQ(std::popcount(diff), 1u)
                        << toString(c.modulation) << " labels " << a << " and " << b;
                }
            }
        }
        EXPECT_GT(neighbors, 0) << toString(c.modulation);
    }
}

TEST(QamModulator, AllPointsRoundTrip) {
    for (const ModCase& c : kModCases) {
        const QamModulator qam(c.modulation);
        const int k = qam.bitsPerSymbol();
        const int M = order(c.modulation);
        Bits bits(static_cast<std::size_t>(M) * static_cast<std::size_t>(k), 0);
        for (int label = 0; label < M; ++label) {
            const Bits one = labelBits(static_cast<std::size_t>(label), k);
            std::copy(one.begin(), one.end(), bits.begin() + label * k);
        }
        std::vector<cf64> syms(static_cast<std::size_t>(M));
        qam.map(bits, syms);
        Bits recovered(bits.size(), 0);
        qam.demapHard(syms, recovered);
        EXPECT_EQ(recovered, bits) << toString(c.modulation);
    }
}

TEST(QamModulator, MillionBitsWithoutNoise) {
    constexpr std::size_t kBits = 1200000;
    for (const ModCase& c : kModCases) {
        const QamModulator qam(c.modulation);
        const int k = qam.bitsPerSymbol();
        ASSERT_EQ(kBits % static_cast<std::size_t>(k), 0u);
        Bits bits(kBits, 0);
        Rng rng(20261222, static_cast<std::uint64_t>(order(c.modulation)));
        rng.bits(bits);
        std::vector<cf64> syms(kBits / static_cast<std::size_t>(k));
        qam.map(bits, syms);
        Bits recovered(kBits, 0);
        qam.demapHard(syms, recovered);
        std::size_t mismatches = 0;
        for (std::size_t i = 0; i < bits.size(); ++i) {
            if (bits[i] != recovered[i]) ++mismatches;
        }
        EXPECT_EQ(mismatches, 0u) << toString(c.modulation);
    }
}

TEST(QamModulator, DecisionIsNearestPoint) {
    constexpr int kPoints = 100000;
    for (const ModCase& c : kModCases) {
        const QamModulator qam(c.modulation);
        const int k = qam.bitsPerSymbol();
        const int M = order(c.modulation);
        Bits labels(static_cast<std::size_t>(M) * static_cast<std::size_t>(k), 0);
        for (int label = 0; label < M; ++label) {
            const Bits one = labelBits(static_cast<std::size_t>(label), k);
            std::copy(one.begin(), one.end(), labels.begin() + label * k);
        }
        std::vector<cf64> constellation(static_cast<std::size_t>(M));
        qam.map(labels, constellation);

        Rng dataRng(20261222, static_cast<std::uint64_t>(100 + order(c.modulation)));
        Rng noiseRng(20261222, static_cast<std::uint64_t>(200 + order(c.modulation)));
        const double variance = conv::qamEnergy(order(c.modulation));
        std::array<std::uint8_t, 6> txBits{};
        std::array<cf64, 1> txSym{};
        std::array<std::uint8_t, 6> decided{};
        std::size_t mismatches = 0;

        for (int point = 0; point < kPoints; ++point) {
            const auto bitSlice = std::span<std::uint8_t>(txBits).first(static_cast<std::size_t>(k));
            dataRng.bits(bitSlice);
            qam.map(std::span<const std::uint8_t>(bitSlice.data(), bitSlice.size()),
                    std::span<cf64>(txSym.data(), txSym.size()));
            noiseRng.addCawgn(std::span<cf64>(txSym.data(), txSym.size()), variance);

            const auto decidedSlice = std::span<std::uint8_t>(decided).first(static_cast<std::size_t>(k));
            qam.demapHard(std::span<const cf64>(txSym.data(), txSym.size()), decidedSlice);

            std::size_t best = 0;
            double bestDistance = std::numeric_limits<double>::infinity();
            for (int index = 0; index < M; ++index) {
                const double d2 = std::norm(txSym[0] - constellation[static_cast<std::size_t>(index)]);
                if (d2 < bestDistance) {
                    bestDistance = d2;
                    best = static_cast<std::size_t>(index);
                }
            }
            for (int b = 0; b < k; ++b) {
                const std::uint8_t expected =
                    static_cast<std::uint8_t>((best >> static_cast<unsigned>(k - 1 - b)) & 1u);
                if (decidedSlice[static_cast<std::size_t>(b)] != expected) ++mismatches;
            }
        }
        EXPECT_EQ(mismatches, 0u) << toString(c.modulation);
    }
}

TEST(QamModulator, FarOutside) {
    for (const ModCase& c : kModCases) {
        const QamModulator qam(c.modulation);
        const int k = qam.bitsPerSymbol();
        const auto [low, high] = outerAxisBits(c.modulation);
        const double inf = std::numeric_limits<double>::infinity();
        struct Extreme {
            double value;
            bool positive;
        };
        const Extreme extremes[] = {
            {1e6, true}, {-1e6, false}, {1e300, true}, {-1e300, false}, {inf, true}, {-inf, false}};
        for (const Extreme& re : extremes) {
            for (const Extreme& im : extremes) {
                const std::array<cf64, 1> syms{cf64{re.value, im.value}};
                std::array<std::uint8_t, 6> decided{};
                const auto out = std::span<std::uint8_t>(decided).first(static_cast<std::size_t>(k));
                qam.demapHard(std::span<const cf64>(syms.data(), syms.size()), out);
                const std::string expected = (re.positive ? high : low) + (im.positive ? high : low);
                EXPECT_EQ(bitsText(out), expected)
                    << toString(c.modulation) << " re=" << re.value << " im=" << im.value;
            }
        }
    }
}

TEST(QamModulator, ZeroGivesPositiveLevel) {
    for (const ModCase& c : kModCases) {
        const QamModulator qam(c.modulation);
        const int k = qam.bitsPerSymbol();
        const std::array<cf64, 1> syms{cf64{0.0, 0.0}};
        std::array<std::uint8_t, 6> decided{};
        const auto out = std::span<std::uint8_t>(decided).first(static_cast<std::size_t>(k));
        qam.demapHard(std::span<const cf64>(syms.data(), syms.size()), out);
        const std::string axis = positiveLevelAxisBits(c.modulation);
        EXPECT_EQ(bitsText(out), axis + axis) << toString(c.modulation);

        std::vector<cf64> checkPos(1);
        qam.map(bitsFromString(axis + axis), checkPos);
        const double levels = static_cast<double>(std::size_t{1} << static_cast<std::size_t>(k / 2));
        const double sqrtE0 = std::sqrt(conv::qamEnergy(order(c.modulation)));
        EXPECT_NEAR(checkPos[0].real(), 1.0 / sqrtE0, 1e-15);
        EXPECT_NEAR(checkPos[0].imag(), 1.0 / sqrtE0, 1e-15);
        (void)levels;
    }
}

TEST(QamModulator, NotANumber) {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    for (const ModCase& c : kModCases) {
        const QamModulator qam(c.modulation);
        const int k = qam.bitsPerSymbol();
        const std::size_t count = static_cast<std::size_t>(k);
        const std::string zeros(count / 2, '0');
        const std::string pos = positiveLevelAxisBits(c.modulation);

        std::array<std::uint8_t, 6> decided{};
        const auto out = std::span<std::uint8_t>(decided).first(count);

        const std::array<cf64, 1> both{cf64{nan, nan}};
        qam.demapHard(std::span<const cf64>(both.data(), both.size()), out);
        EXPECT_EQ(bitsText(out), zeros + zeros) << toString(c.modulation);

        const std::array<cf64, 1> realNan{cf64{nan, 0.0}};
        qam.demapHard(std::span<const cf64>(realNan.data(), realNan.size()), out);
        EXPECT_EQ(bitsText(out), zeros + pos) << toString(c.modulation);

        const std::array<cf64, 1> imagNan{cf64{0.0, nan}};
        qam.demapHard(std::span<const cf64>(imagNan.data(), imagNan.size()), out);
        EXPECT_EQ(bitsText(out), pos + zeros) << toString(c.modulation);
    }
}

TEST(QamModulator, WrongSizesThrow) {
    for (const ModCase& c : kModCases) {
        const QamModulator qam(c.modulation);
        const auto k = static_cast<std::size_t>(c.bitsPerSymbol);
        const std::size_t symbols = 4;
        const std::size_t bitsCount = symbols * k;
        std::vector<cf64> syms(symbols, cf64{0.0, 0.0});
        const Bits good(bitsCount, 0);
        Bits tooFew(bitsCount - 1, 0);
        Bits tooMany(bitsCount + 1, 0);
        (void)good;

        EXPECT_THROW(qam.map(tooFew, syms), std::invalid_argument);
        EXPECT_THROW(qam.map(tooMany, syms), std::invalid_argument);
        EXPECT_THROW(qam.demapHard(syms, tooFew), std::invalid_argument);
        EXPECT_THROW(qam.demapHard(syms, tooMany), std::invalid_argument);
    }
}

TEST(QamModulator, EmptyInput) {
    for (const ModCase& c : kModCases) {
        const QamModulator qam(c.modulation);
        const Bits emptyBits;
        std::vector<cf64> emptySyms;
        Bits emptyOut;
        EXPECT_NO_THROW(qam.map(emptyBits, emptySyms));
        EXPECT_NO_THROW(qam.demapHard(emptySyms, emptyOut));
    }
}

TEST(QamModulator, InvalidModulationThrows) {
    const int invalidValues[] = {0, 1, 2, 3, 8, 32};
    for (const int value : invalidValues) {
        EXPECT_THROW(static_cast<void>(QamModulator(static_cast<Modulation>(value))), std::invalid_argument)
            << "modulation=" << value;
    }
}

TEST(QamModulator, GoldenData) {
    json j;
    {
        std::ifstream in(sourcePath("tests/golden/qam.json"));
        ASSERT_TRUE(in.good());
        in >> j;
    }

    for (const auto& entry : j.at("constellations")) {
        const int modValue = entry.at("modulation").get<int>();
        const QamModulator qam(static_cast<Modulation>(modValue));
        const auto& points = entry.at("points");
        ASSERT_FALSE(points.empty()) << modValue;
        double energySum = 0.0;
        for (const auto& point : points) {
            const std::string bitsString = point.at("bits").get<std::string>();
            const Bits bits = bitsFromString(bitsString);
            ASSERT_EQ(bits.size(), static_cast<std::size_t>(qam.bitsPerSymbol())) << bitsString;
            std::vector<cf64> syms(1);
            qam.map(bits, syms);
            expectRelative(syms[0].real(), point.at("re").get<double>(), 1e-9,
                           "constellation " + std::to_string(modValue) + " bits " + bitsString + " re");
            expectRelative(syms[0].imag(), point.at("im").get<double>(), 1e-9,
                           "constellation " + std::to_string(modValue) + " bits " + bitsString + " im");
            energySum += std::norm(syms[0]);
        }
        expectRelative(energySum / static_cast<double>(points.size()), entry.at("average_energy").get<double>(),
                       1e-9, "constellation " + std::to_string(modValue) + " average energy");
    }

    for (const auto& entry : j.at("frames")) {
        const std::string name = entry.at("name").get<std::string>();
        const int modValue = entry.at("modulation").get<int>();
        PacketParams packet;
        packet.payloadBitsPerPacket = entry.at("payload_bits").get<int>();
        const auto seed = entry.at("seed").get<std::uint64_t>();
        const auto stream = entry.at("stream").get<std::uint64_t>();
        const auto frameBits = static_cast<std::size_t>(entry.at("frame_bits").get<int>());
        Bits bits(frameBits, 0);
        const BitSource source(packet);
        Rng rng(seed, stream);
        source.fillFrame(rng, bits);
        const QamModulator qam(static_cast<Modulation>(modValue));
        const auto k = static_cast<std::size_t>(qam.bitsPerSymbol());
        ASSERT_EQ(bits.size() % k, 0u) << name;
        std::vector<cf64> syms(bits.size() / k);
        qam.map(bits, syms);
        const auto& expected = entry.at("symbols");
        ASSERT_EQ(syms.size(), expected.size()) << name;
        for (std::size_t i = 0; i < syms.size(); ++i) {
            const auto& pair = expected.at(i);
            ASSERT_EQ(pair.size(), 2u) << name << " symbol " << i;
            expectRelative(syms[i].real(), pair.at(0).get<double>(), 1e-9, name + " symbol " + std::to_string(i) + " re");
            expectRelative(syms[i].imag(), pair.at(1).get<double>(), 1e-9, name + " symbol " + std::to_string(i) + " im");
        }
    }

    for (const auto& entry : j.at("decisions")) {
        const std::string name = entry.at("name").get<std::string>();
        const int modValue = entry.at("modulation").get<int>();
        const QamModulator qam(static_cast<Modulation>(modValue));
        const auto& symbols = entry.at("symbols");
        const auto& expectedBits = entry.at("bits");
        ASSERT_EQ(symbols.size(), expectedBits.size()) << name;
        std::vector<cf64> syms(symbols.size());
        for (std::size_t i = 0; i < symbols.size(); ++i) {
            const auto& pair = symbols.at(i);
            ASSERT_EQ(pair.size(), 2u) << name << " symbol " << i;
            syms[i] = cf64{pair.at(0).get<double>(), pair.at(1).get<double>()};
        }
        const auto k = static_cast<std::size_t>(qam.bitsPerSymbol());
        Bits decided(syms.size() * k, 0);
        qam.demapHard(syms, decided);
        for (std::size_t i = 0; i < syms.size(); ++i) {
            const std::string expected = expectedBits.at(i).get<std::string>();
            ASSERT_EQ(expected.size(), k) << name << " symbol " << i;
            const auto actual = std::span<const std::uint8_t>(decided).subspan(i * k, k);
            EXPECT_EQ(bitsText(actual), expected) << name << " symbol " << i;
        }
    }
}

}  // namespace
}  // namespace ofdm
