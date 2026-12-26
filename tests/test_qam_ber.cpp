// Unit tests for the exact AWGN bit error rate and its inverse.
#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>

#include <nlohmann/json.hpp>

#include "ofdm/core/conventions.hpp"
#include "ofdm/core/types.hpp"
#include "ofdm/link/qam_ber.hpp"

namespace ofdm {
namespace {

using json = nlohmann::json;

std::string sourcePath(const std::string& rel) { return std::string(OFDM_SOURCE_DIR) + "/" + rel; }

void expectRelative(double actual, double expected, double tolerance, const std::string& label) {
    const double error = std::abs(actual - expected);
    if (expected == 0.0) {
        EXPECT_LE(error, tolerance) << label;
    } else {
        EXPECT_LE(error / std::abs(expected), tolerance) << label << " actual=" << actual
                                                         << " expected=" << expected;
    }
}

TEST(QamBer, ValuesOfTheTable) {
    constexpr Modulation kMods[3] = {Modulation::QPSK, Modulation::QAM16, Modulation::QAM64};
    const double snrs[5] = {0.0, 10.0, 15.0, 20.0, 25.0};
    const double expected[5][3] = {
        {1.5866e-1, 2.8728e-1, 3.5986e-1},
        {7.8270e-4, 5.8993e-2, 1.5255e-1},
        {9.3610e-9, 4.4654e-3, 6.4159e-2},
        {7.6199e-24, 2.9041e-6, 8.4864e-3},
        {4.8035e-71, 6.8430e-16, 3.0401e-5},
    };
    for (std::size_t s = 0; s < 5; ++s) {
        for (std::size_t m = 0; m < 3; ++m) {
            const double actual = qamBer(kMods[m], conv::dbToLin(snrs[s]));
            EXPECT_LT(std::abs(actual - expected[s][m]) / expected[s][m], 1e-4)
                << toString(kMods[m]) << " at " << snrs[s] << " dB";
        }
    }
}

TEST(QamBer, Limits) {
    constexpr Modulation kMods[3] = {Modulation::QPSK, Modulation::QAM16, Modulation::QAM64};
    for (const Modulation m : kMods) {
        EXPECT_NEAR(qamBer(m, 0.0), 0.5, 1e-14) << toString(m);
        EXPECT_EQ(qamBer(m, std::numeric_limits<double>::infinity()), 0.0) << toString(m);
    }
}

TEST(QamBer, FallsWithTheSnr) {
    constexpr Modulation kMods[3] = {Modulation::QPSK, Modulation::QAM16, Modulation::QAM64};
    for (const Modulation m : kMods) {
        for (double snrDb = -30.0; snrDb <= 50.0; snrDb += 0.5) {
            const double current = qamBer(m, conv::dbToLin(snrDb));
            if (current <= 1e-300) break;
            const double next = qamBer(m, conv::dbToLin(snrDb + 0.5));
            EXPECT_LT(next, current) << toString(m) << " at " << snrDb << " dB";
        }
    }
}

TEST(QamBer, ForwardAndBack) {
    constexpr Modulation kMods[3] = {Modulation::QPSK, Modulation::QAM16, Modulation::QAM64};
    for (const Modulation m : kMods) {
        for (int step = 0; step <= 100; ++step) {
            const double snrDb = 0.25 * static_cast<double>(step);
            const double ber = qamBer(m, conv::dbToLin(snrDb));
            if (ber <= 1e-300) continue;
            const double back = qamSnrDbForBer(m, ber);
            EXPECT_NEAR(back, snrDb, 1e-9) << toString(m) << " at " << snrDb << " dB";
        }
    }
}

TEST(QamBer, InverseLimits) {
    constexpr Modulation kMods[3] = {Modulation::QPSK, Modulation::QAM16, Modulation::QAM64};
    for (const Modulation m : kMods) {
        EXPECT_EQ(qamSnrDbForBer(m, 0.6), -30.0) << toString(m);
        EXPECT_EQ(qamSnrDbForBer(m, 0.0), 50.0) << toString(m);
    }
}

TEST(QamBer, InvalidArgumentsThrow) {
    constexpr Modulation kMods[3] = {Modulation::QPSK, Modulation::QAM16, Modulation::QAM64};
    const double nan = std::numeric_limits<double>::quiet_NaN();
    for (const Modulation m : kMods) {
        EXPECT_THROW(static_cast<void>(qamBer(m, -1.0)), std::invalid_argument);
        EXPECT_THROW(static_cast<void>(qamBer(m, nan)), std::invalid_argument);
        EXPECT_THROW(static_cast<void>(qamSnrDbForBer(m, -0.1)), std::invalid_argument);
        EXPECT_THROW(static_cast<void>(qamSnrDbForBer(m, nan)), std::invalid_argument);
    }
}

TEST(QamBer, GoldenData) {
    json golden;
    {
        std::ifstream in(sourcePath("tests/golden/adaptation.json"));
        ASSERT_TRUE(in.good());
        in >> golden;
    }
    for (const auto& entry : golden.at("ber")) {
        const auto m = static_cast<Modulation>(entry.at("modulation").get<int>());
        const double snrDb = entry.at("snr_db").get<double>();
        const double expected = entry.at("ber").get<double>();
        const double actual = qamBer(m, conv::dbToLin(snrDb));
        expectRelative(actual, expected, 1e-9,
                       "ber " + toString(m) + " at " + std::to_string(snrDb) + " dB");
    }
    for (const auto& entry : golden.at("inverse")) {
        const auto m = static_cast<Modulation>(entry.at("modulation").get<int>());
        const double ber = entry.at("ber").get<double>();
        const double expected = entry.at("snr_db").get<double>();
        const double actual = qamSnrDbForBer(m, ber);
        EXPECT_LE(std::abs(actual - expected), 1e-9)
            << "inverse " << toString(m) << " ber=" << ber << " actual=" << actual
            << " expected=" << expected;
    }
}

}  // namespace
}  // namespace ofdm
