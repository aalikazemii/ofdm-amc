// Unit tests for the all-SNR-points runner MonteCarloRunner.
// Spec: section 6, activity 2.7; C10, [MC-1].
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "ofdm/core/config.hpp"
#include "ofdm/core/types.hpp"
#include "ofdm/sim/link_simulator.hpp"
#include "ofdm/sim/metrics.hpp"
#include "ofdm/sim/monte_carlo_runner.hpp"
#include "ofdm/sim/result_writer.hpp"

namespace ofdm {
namespace {

using json = nlohmann::json;

std::string sourcePath(const std::string& rel) { return std::string(OFDM_SOURCE_DIR) + "/" + rel; }

void expectRelative(double actual, double expected, double tolerance, const std::string& label) {
    const double scale = std::max(1.0, std::abs(expected));
    EXPECT_LE(std::abs(actual - expected) / scale, tolerance)
        << label << " actual=" << actual << " expected=" << expected;
}

void expectSamePoint(const PointResult& a, const PointResult& b, const std::string& label) {
    EXPECT_DOUBLE_EQ(a.snrDb, b.snrDb) << label;
    EXPECT_EQ(a.metrics.frames, b.metrics.frames) << label;
    EXPECT_EQ(a.metrics.bitErrors, b.metrics.bitErrors) << label;
    EXPECT_EQ(a.metrics.bits, b.metrics.bits) << label;
    EXPECT_EQ(a.metrics.packetErrors, b.metrics.packetErrors) << label;
    EXPECT_EQ(a.metrics.packets, b.metrics.packets) << label;
    EXPECT_EQ(a.metrics.goodPayloadBits, b.metrics.goodPayloadBits) << label;
    EXPECT_EQ(a.metrics.switches, b.metrics.switches) << label;
    for (int i = 0; i < kNumModulations; ++i) {
        EXPECT_EQ(a.usage[static_cast<std::size_t>(i)], b.usage[static_cast<std::size_t>(i)])
            << label << " usage " << i;
    }
}

ConfigPtr withChanges(ConfigPtr base, const std::function<void(SimConfig&)>& change) {
    SimConfig copy = *base;
    change(copy);
    return std::make_shared<const SimConfig>(std::move(copy));
}

TEST(MonteCarloRunner, GoldenData) {
    json golden;
    {
        std::ifstream in(sourcePath("tests/golden/run_results.json"));
        ASSERT_TRUE(in.good());
        in >> golden;
    }

    const std::vector<std::string> names = {"run_demo_qpsk", "run_demo_16qam_clean", "run_default_qpsk",
                                            "run_default_64qam"};
    for (const std::string& name : names) {
        const ConfigPtr cfg = loadConfig(sourcePath("tests/golden/run/" + name + ".json"));
        const Derived derived = derive(*cfg);
        MonteCarloRunner runner(cfg);
        const std::vector<PointResult> points = runner.run();
        const auto& expectedPoints = golden.at(name);
        ASSERT_EQ(points.size(), expectedPoints.size()) << name;
        ASSERT_EQ(runner.pointCount(), expectedPoints.size()) << name;

        for (std::size_t i = 0; i < points.size(); ++i) {
            const auto& expected = expectedPoints.at(i);
            const PointResult& actual = points[i];
            const std::string label = name + " point " + std::to_string(i);
            expectRelative(actual.snrDb, expected.at("snr_db").get<double>(), 1e-9, label + " snr_db");
            EXPECT_EQ(actual.metrics.frames, expected.at("frames").get<std::int64_t>()) << label;
            EXPECT_EQ(actual.metrics.bits, expected.at("bits").get<std::int64_t>()) << label;
            EXPECT_EQ(actual.metrics.bitErrors, expected.at("bit_errors").get<std::int64_t>()) << label;
            EXPECT_EQ(actual.metrics.packets, expected.at("packets").get<std::int64_t>()) << label;
            EXPECT_EQ(actual.metrics.packetErrors, expected.at("packet_errors").get<std::int64_t>()) << label;
            EXPECT_EQ(actual.usage[0], expected.at("frames_qpsk").get<std::int64_t>()) << label;
            EXPECT_EQ(actual.usage[1], expected.at("frames_16qam").get<std::int64_t>()) << label;
            EXPECT_EQ(actual.usage[2], expected.at("frames_64qam").get<std::int64_t>()) << label;
            EXPECT_EQ(actual.metrics.switches, expected.at("modulation_changes").get<std::int64_t>()) << label;

            expectRelative(actual.metrics.ber(), expected.at("ber").get<double>(), 1e-9, label + " ber");
            expectRelative(actual.metrics.per(), expected.at("per").get<double>(), 1e-9, label + " per");
            expectRelative(actual.metrics.goodputBps(derived.tFrameS), expected.at("goodput_bps").get<double>(),
                           1e-9, label + " goodput_bps");
            expectRelative(actual.metrics.spectralEfficiency(derived.tFrameS, derived.occupiedBwHz),
                           expected.at("spectral_efficiency").get<double>(), 1e-9,
                           label + " spectral_efficiency");
            const Interval interval = wilsonInterval(actual.metrics.packetErrors, actual.metrics.packets);
            expectRelative(interval.low, expected.at("per_ci_low").get<double>(), 1e-9, label + " per_ci_low");
            expectRelative(interval.high, expected.at("per_ci_high").get<double>(), 1e-9, label + " per_ci_high");
        }
    }
}

TEST(MonteCarloRunner, OrderDoesNotMatter) {
    const ConfigPtr cfg = loadConfig(sourcePath("tests/golden/run/run_demo_qpsk.json"));
    MonteCarloRunner runner(cfg);
    const std::vector<PointResult> forward = runner.run();
    ASSERT_GT(forward.size(), 1u);
    for (std::size_t offset = 0; offset < forward.size(); ++offset) {
        const std::size_t index = forward.size() - 1 - offset;
        const PointResult reverse = runner.runPoint(index);
        expectSamePoint(reverse, forward[index], "point " + std::to_string(index));
    }
}

TEST(MonteCarloRunner, CallsBackAfterEachPoint) {
    const ConfigPtr cfg = loadConfig(sourcePath("tests/golden/run/run_demo_qpsk.json"));
    MonteCarloRunner runner(cfg);
    std::vector<double> callbackSnrs;
    runner.run([&](const PointResult& point) { callbackSnrs.push_back(point.snrDb); });

    const std::vector<double> snrs = snrPoints(*cfg);
    ASSERT_EQ(callbackSnrs.size(), snrs.size());
    for (std::size_t i = 0; i < snrs.size(); ++i) {
        EXPECT_DOUBLE_EQ(callbackSnrs[i], snrs[i]) << "point " << i;
    }
}

TEST(MonteCarloRunner, RejectsMissingBlocks) {
    const ConfigPtr defaultFile = loadConfig(sourcePath("configs/default.json"));
    {
        const ConfigPtr awgn = withChanges(defaultFile, [](SimConfig& c) { c.channel.type = "awgn"; });
        ConfigPtr cfg = withChanges(awgn, [](SimConfig& c) { c.la.policy = "threshold"; });
        try {
            MonteCarloRunner runner(cfg);
            FAIL() << "threshold policy must be rejected";
        } catch (const ConfigError& e) {
            const std::string message = e.what();
            EXPECT_NE(message.find("link_adaptation.policy"), std::string::npos) << message;
            EXPECT_NE(message.find("threshold"), std::string::npos) << message;
        }
    }
    {
        const ConfigPtr awgn = withChanges(defaultFile, [](SimConfig& c) { c.channel.type = "awgn"; });
        const ConfigPtr fixed = withChanges(awgn, [](SimConfig& c) { c.la.policy = "fixed"; });
        ConfigPtr cfg = withChanges(fixed, [](SimConfig& c) { c.receiver.estimator = "ls_linear"; });
        try {
            MonteCarloRunner runner(cfg);
            FAIL() << "ls_linear estimator must be rejected";
        } catch (const ConfigError& e) {
            const std::string message = e.what();
            EXPECT_NE(message.find("receiver.estimator"), std::string::npos) << message;
            EXPECT_NE(message.find("ls_linear"), std::string::npos) << message;
        }
    }
    {
        const ConfigPtr awgn = withChanges(defaultFile, [](SimConfig& c) { c.channel.type = "awgn"; });
        const ConfigPtr fixed = withChanges(awgn, [](SimConfig& c) { c.la.policy = "fixed"; });
        const ConfigPtr perfect = withChanges(fixed, [](SimConfig& c) { c.receiver.estimator = "perfect"; });
        ConfigPtr cfg = withChanges(perfect, [](SimConfig& c) { c.receiver.equalizer = "mmse"; });
        try {
            MonteCarloRunner runner(cfg);
            FAIL() << "mmse equalizer must be rejected";
        } catch (const ConfigError& e) {
            const std::string message = e.what();
            EXPECT_NE(message.find("receiver.equalizer"), std::string::npos) << message;
            EXPECT_NE(message.find("mmse"), std::string::npos) << message;
        }
    }
    {
        const ConfigPtr awgn = withChanges(defaultFile, [](SimConfig& c) { c.channel.type = "awgn"; });
        const ConfigPtr fixed = withChanges(awgn, [](SimConfig& c) { c.la.policy = "fixed"; });
        const ConfigPtr perfect = withChanges(fixed, [](SimConfig& c) { c.receiver.estimator = "perfect"; });
        ConfigPtr cfg = withChanges(perfect, [](SimConfig& c) { c.receiver.noiseVariance = "null_bins"; });
        try {
            MonteCarloRunner runner(cfg);
            FAIL() << "null_bins noise variance must be rejected";
        } catch (const ConfigError& e) {
            const std::string message = e.what();
            EXPECT_NE(message.find("receiver.noise_variance"), std::string::npos) << message;
            EXPECT_NE(message.find("null_bins"), std::string::npos) << message;
        }
    }
    try {
        MonteCarloRunner runner(defaultFile);
        FAIL() << "configs/default.json must be rejected in Phase 2";
    } catch (const ConfigError& e) {
        const std::string message = e.what();
        EXPECT_NE(message.find("channel.type"), std::string::npos) << message;
        EXPECT_NE(message.find("tdl"), std::string::npos) << message;
    }
}

TEST(MonteCarloRunner, IndexOutOfRangeThrows) {
    const ConfigPtr cfg = loadConfig(sourcePath("tests/golden/run/run_demo_16qam_clean.json"));
    MonteCarloRunner runner(cfg);
    ASSERT_EQ(runner.pointCount(), 1u);
    EXPECT_THROW(static_cast<void>(runner.runPoint(1)), std::out_of_range);
    EXPECT_THROW(static_cast<void>(runner.runPoint(1000)), std::out_of_range);
}

TEST(MonteCarloRunner, NullConfigThrows) {
    EXPECT_THROW(MonteCarloRunner(nullptr), std::invalid_argument);
}

}  // namespace
}  // namespace ofdm
