// Unit tests for the switching thresholds and the threshold policy. Spec: [LA-1], [LA-2], [LA-4].
#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <limits>
#include <span>
#include <stdexcept>
#include <string>

#include <nlohmann/json.hpp>

#include "ofdm/core/types.hpp"
#include "ofdm/link/fixed_policy.hpp"
#include "ofdm/link/icqi_estimator.hpp"
#include "ofdm/link/threshold_policy.hpp"

namespace ofdm {
namespace {

using json = nlohmann::json;

std::string sourcePath(const std::string& rel) { return std::string(OFDM_SOURCE_DIR) + "/" + rel; }

/// Returns the value of the requested modulation: postSnr[modulationIndex(m)].
class PerModulationCqi final : public ICqiEstimator {
public:
    double effectiveSnrDb(std::span<const double> postSnr, Modulation m) const override {
        return postSnr[static_cast<std::size_t>(modulationIndex(m))];
    }
};

Modulation decide(ThresholdPolicy& policy, double qpsk, double qam16, double qam64) {
    const std::array<double, 3> values = {qpsk, qam16, qam64};
    return policy.select(values);
}

TEST(Thresholds, Values) {
    const std::array<double, 3> base = switchingThresholdsDb(0.10, 0.0, 1040);
    const double expected[3] = {11.400917236039188, 18.217376538584944, 24.293001966917785};
    for (std::size_t i = 0; i < 3; ++i) {
        EXPECT_NEAR(base[i], expected[i], 1e-4) << i;
    }
    const std::array<double, 3> withMargin = switchingThresholdsDb(0.10, 3.0, 1040);
    for (std::size_t i = 0; i < 3; ++i) {
        EXPECT_DOUBLE_EQ(withMargin[i], base[i] + 3.0) << i;
    }
}

TEST(Thresholds, InvalidArgumentsThrow) {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    EXPECT_THROW(static_cast<void>(switchingThresholdsDb(0.0, 0.0, 1040)), std::invalid_argument);
    EXPECT_THROW(static_cast<void>(switchingThresholdsDb(1.0, 0.0, 1040)), std::invalid_argument);
    EXPECT_THROW(static_cast<void>(switchingThresholdsDb(-0.1, 0.0, 1040)), std::invalid_argument);
    EXPECT_THROW(static_cast<void>(switchingThresholdsDb(1.1, 0.0, 1040)), std::invalid_argument);
    EXPECT_THROW(static_cast<void>(switchingThresholdsDb(nan, 0.0, 1040)), std::invalid_argument);
    EXPECT_THROW(static_cast<void>(switchingThresholdsDb(0.1, 0.0, 0)), std::invalid_argument);
    EXPECT_THROW(static_cast<void>(switchingThresholdsDb(0.1, 0.0, -1)), std::invalid_argument);
    EXPECT_THROW(static_cast<void>(switchingThresholdsDb(0.1, nan, 1040)), std::invalid_argument);
    EXPECT_THROW(static_cast<void>(switchingThresholdsDb(0.1, inf, 1040)), std::invalid_argument);
}

TEST(ThresholdPolicy, Example) {
    PerModulationCqi cqi;
    ThresholdPolicy policy(cqi, {14.40, 21.22, 27.29}, 1.0);
    const double values[9] = {20.0, 21.5, 22.3, 21.3, 21.1, 28.4, 27.4, 27.0, 10.0};
    const Modulation expected[9] = {Modulation::QPSK, Modulation::QPSK, Modulation::QAM16,
                                    Modulation::QAM16, Modulation::QPSK, Modulation::QAM64,
                                    Modulation::QAM64, Modulation::QAM16, Modulation::QPSK};
    for (std::size_t i = 0; i < 9; ++i) {
        const std::array<double, 3> triple = {values[i], values[i], values[i]};
        EXPECT_EQ(policy.select(triple), expected[i]) << "step " << i << " value " << values[i];
    }
}

TEST(ThresholdPolicy, ValueOnTheLimitCounts) {
    PerModulationCqi cqi;
    ThresholdPolicy policy(cqi, {14.0, 21.0, 27.0}, 1.0);
    EXPECT_EQ(decide(policy, 22.0, 22.0, 22.0), Modulation::QAM16);
    EXPECT_EQ(decide(policy, 21.0, 21.0, 21.0), Modulation::QAM16);
}

TEST(ThresholdPolicy, DirectStepTo64Qam) {
    PerModulationCqi cqi;
    ThresholdPolicy policy(cqi, {14.0, 21.0, 27.0}, 1.0);
    EXPECT_EQ(decide(policy, 14.0, 20.0, 28.0), Modulation::QAM64);
}

TEST(ThresholdPolicy, EachModulationUsesItsOwnValue) {
    PerModulationCqi cqi;
    ThresholdPolicy policy(cqi, {14.0, 21.0, 27.0}, 1.0);
    // Only 16-QAM meets its own up condition T + hysteresis; the same value on another
    // modulation must not be used for it.
    EXPECT_EQ(decide(policy, 10.0, 22.0, 10.0), Modulation::QAM16);
    policy.reset();
    EXPECT_EQ(decide(policy, 30.0, 10.0, 10.0), Modulation::QPSK);
}

TEST(ThresholdPolicy, ResetStartsWithQpsk) {
    PerModulationCqi cqi;
    ThresholdPolicy policy(cqi, {14.0, 21.0, 27.0}, 1.0);
    ASSERT_EQ(decide(policy, 30.0, 30.0, 30.0), Modulation::QAM64);
    policy.reset();
    EXPECT_EQ(decide(policy, 21.5, 21.5, 21.5), Modulation::QPSK);
}

TEST(ThresholdPolicy, InvalidArgumentsThrow) {
    PerModulationCqi cqi;
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    EXPECT_THROW(ThresholdPolicy(cqi, {nan, 21.0, 27.0}, 1.0), std::invalid_argument);
    EXPECT_THROW(ThresholdPolicy(cqi, {14.0, inf, 27.0}, 1.0), std::invalid_argument);
    EXPECT_THROW(ThresholdPolicy(cqi, {14.0, 21.0, nan}, 1.0), std::invalid_argument);
    EXPECT_THROW(ThresholdPolicy(cqi, {14.0, 14.0, 27.0}, 1.0), std::invalid_argument);
    EXPECT_THROW(ThresholdPolicy(cqi, {15.0, 14.0, 27.0}, 1.0), std::invalid_argument);
    EXPECT_THROW(ThresholdPolicy(cqi, {14.0, 27.0, 21.0}, 1.0), std::invalid_argument);
    EXPECT_THROW(ThresholdPolicy(cqi, {14.0, 21.0, 27.0}, -0.1), std::invalid_argument);
    EXPECT_THROW(ThresholdPolicy(cqi, {14.0, 21.0, 27.0}, nan), std::invalid_argument);
    EXPECT_THROW(ThresholdPolicy(cqi, {14.0, 21.0, 27.0}, inf), std::invalid_argument);
}

TEST(ThresholdPolicy, GoldenData) {
    json golden;
    {
        std::ifstream in(sourcePath("tests/golden/adaptation.json"));
        ASSERT_TRUE(in.good());
        in >> golden;
    }
    PerModulationCqi cqi;
    for (const auto& entry : golden.at("policy")) {
        const std::string name = entry.at("name").get<std::string>();
        const std::array<double, 3> thresholds =
            entry.at("thresholds_db").get<std::array<double, 3>>();
        const double hysteresis = entry.at("hysteresis_db").get<double>();
        ThresholdPolicy policy(cqi, thresholds, hysteresis);
        policy.reset();
        const auto& decisions = entry.at("decisions");
        ASSERT_EQ(entry.at("effective_db").size(), decisions.size()) << name;
        for (std::size_t i = 0; i < decisions.size(); ++i) {
            const std::array<double, 3> values =
                entry.at("effective_db").at(i).get<std::array<double, 3>>();
            const auto actual = static_cast<int>(policy.select(values));
            const int expected = decisions.at(i).get<int>();
            EXPECT_EQ(actual, expected) << name << " step " << i;
        }
    }
}

TEST(FixedPolicy, AlwaysTheSame) {
    for (const Modulation m :
         {Modulation::QPSK, Modulation::QAM16, Modulation::QAM64}) {
        FixedPolicy policy(m);
        const double values[3] = {0.0, 15.0, 40.0};
        const std::span<const double> all(values, 3);
        EXPECT_EQ(policy.select(all), m);
        EXPECT_EQ(policy.select(std::span<const double>(values, 1)), m);
        policy.reset();
        EXPECT_EQ(policy.select(std::span<const double>(values + 2, 1)), m);
    }
}

}  // namespace
}  // namespace ofdm
