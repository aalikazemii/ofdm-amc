// Unit tests for the effective SNR estimator.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <limits>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "ofdm/core/conventions.hpp"
#include "ofdm/core/types.hpp"
#include "ofdm/link/effective_snr_estimator.hpp"

namespace ofdm {
namespace {

using json = nlohmann::json;

std::string sourcePath(const std::string& rel) { return std::string(OFDM_SOURCE_DIR) + "/" + rel; }

constexpr Modulation kMods[3] = {Modulation::QPSK, Modulation::QAM16, Modulation::QAM64};

TEST(EffectiveSnr, EqualValues) {
    EffectiveSnrEstimator estimator;
    const double snrs[5] = {5.0, 10.0, 15.0, 20.0, 25.0};
    std::vector<double> values(2450);
    for (const Modulation m : kMods) {
        for (const double snrDb : snrs) {
            std::fill(values.begin(), values.end(), conv::dbToLin(snrDb));
            const double actual = estimator.effectiveSnrDb(values, m);
            EXPECT_NEAR(actual, snrDb, 1e-6) << toString(m) << " at " << snrDb << " dB";
        }
    }
}

TEST(EffectiveSnr, Examples) {
    EffectiveSnrEstimator estimator;
    auto make = [](double aDb, double bDb) {
        std::vector<double> v(32);
        for (std::size_t i = 0; i < v.size(); ++i) {
            v[i] = conv::dbToLin(i < 16 ? aDb : bDb);
        }
        return v;
    };
    {
        const std::vector<double> values = make(10.0, 20.0);
        const double expected[3] = {10.524, 11.893, 13.981};
        for (std::size_t i = 0; i < 3; ++i) {
            EXPECT_NEAR(estimator.effectiveSnrDb(values, kMods[i]), expected[i], 1e-3)
                << toString(kMods[i]);
        }
    }
    {
        const std::vector<double> values = make(15.0, 25.0);
        const double expected[3] = {15.181, 15.777, 17.294};
        for (std::size_t i = 0; i < 3; ++i) {
            EXPECT_NEAR(estimator.effectiveSnrDb(values, kMods[i]), expected[i], 1e-3)
                << toString(kMods[i]);
        }
    }
}

TEST(EffectiveSnr, NeverAboveTheAverageSnr) {
    EffectiveSnrEstimator estimator;
    std::mt19937_64 engine(20261226);
    std::vector<double> values(175);
    for (int set = 0; set < 200; ++set) {
        const double meanDb = 30.0 * static_cast<double>(set) / 199.0;
        const double meanLinear = conv::dbToLin(meanDb);
        std::exponential_distribution<double> distribution(1.0 / meanLinear);
        double sum = 0.0;
        for (double& value : values) {
            value = distribution(engine);
            sum += value;
        }
        const double averageDb = conv::linToDb(sum / static_cast<double>(values.size()));
        for (const Modulation m : kMods) {
            const double effective = estimator.effectiveSnrDb(values, m);
            EXPECT_LE(effective, averageDb + 1e-9)
                << "set " << set << " " << toString(m) << " mean " << meanDb << " dB";
        }
    }
}

TEST(EffectiveSnr, OrderDoesNotMatter) {
    EffectiveSnrEstimator estimator;
    std::vector<double> values = {0.5, 3.0, 10.0, 100.0, 0.01, 7.5, 1.2, 40.0, 0.0001, 25.0};
    std::vector<double> reversed(values.rbegin(), values.rend());
    for (const Modulation m : kMods) {
        EXPECT_NEAR(estimator.effectiveSnrDb(values, m), estimator.effectiveSnrDb(reversed, m),
                    1e-9)
            << toString(m);
    }
}

TEST(EffectiveSnr, AlwaysFinite) {
    EffectiveSnrEstimator estimator;
    constexpr std::size_t kCount = 175;
    const double fills[3] = {0.0, 1e-30, 1e30};
    for (const double fill : fills) {
        const std::vector<double> values(kCount, fill);
        for (const Modulation m : kMods) {
            const double actual = estimator.effectiveSnrDb(values, m);
            EXPECT_TRUE(std::isfinite(actual)) << toString(m) << " fill " << fill;
            EXPECT_GE(actual, -30.0);
            EXPECT_LE(actual, 50.0);
        }
    }
    std::vector<double> mixed(kCount);
    for (std::size_t i = 0; i < kCount; ++i) mixed[i] = (i % 2 == 0) ? 0.0 : 1e30;
    for (const Modulation m : kMods) {
        const double actual = estimator.effectiveSnrDb(mixed, m);
        EXPECT_TRUE(std::isfinite(actual)) << toString(m);
        EXPECT_GE(actual, -30.0);
        EXPECT_LE(actual, 50.0);
    }
}

TEST(EffectiveSnr, InvalidArgumentsThrow) {
    EffectiveSnrEstimator estimator;
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const std::vector<double> empty;
    const std::vector<double> negative = {1.0, -0.5};
    const std::vector<double> withNan = {1.0, nan};
    for (const Modulation m : kMods) {
        EXPECT_THROW(static_cast<void>(estimator.effectiveSnrDb(empty, m)), std::invalid_argument);
        EXPECT_THROW(static_cast<void>(estimator.effectiveSnrDb(negative, m)), std::invalid_argument);
        EXPECT_THROW(static_cast<void>(estimator.effectiveSnrDb(withNan, m)), std::invalid_argument);
    }
}

TEST(EffectiveSnr, GoldenData) {
    json golden;
    {
        std::ifstream in(sourcePath("tests/golden/adaptation.json"));
        ASSERT_TRUE(in.good());
        in >> golden;
    }
    EffectiveSnrEstimator estimator;
    for (const auto& entry : golden.at("effective")) {
        const std::string name = entry.at("name").get<std::string>();
        const std::vector<double> values = entry.at("snr").get<std::vector<double>>();
        const auto& expected = entry.at("effective_db");
        ASSERT_EQ(expected.size(), 3u) << name;
        for (std::size_t i = 0; i < 3; ++i) {
            const double actual = estimator.effectiveSnrDb(values, kMods[i]);
            const double want = expected.at(i).get<double>();
            EXPECT_LE(std::abs(actual - want), 1e-9)
                << name << " " << toString(kMods[i]) << " actual=" << actual << " expected=" << want;
        }
    }
}

}  // namespace
}  // namespace ofdm
