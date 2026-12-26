// Unit tests for complete adaptive links through MonteCarloRunner.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <memory>
#include <string>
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

SimConfig adaptiveBase() {
    SimConfig cfg;
    cfg.profile = "adaptive-test";
    cfg.seed = 20261226;
    cfg.receiver.estimator = "perfect";
    cfg.receiver.equalizer = "zf";
    cfg.receiver.noiseVariance = "genie";
    cfg.la.policy = "threshold";
    cfg.la.targetPer = 0.10;
    cfg.la.marginDb = 3.0;
    cfg.la.hysteresisDb = 1.0;
    cfg.la.feedbackDelayFrames = 1;
    cfg.sweep.minFrames = 20;
    cfg.sweep.maxFrames = 20;
    cfg.sweep.minPacketErrors = 1;
    return cfg;
}

PointResult runSingle(const SimConfig& cfg, double snrDb) {
    SimConfig copy = cfg;
    copy.sweep.snrDb = {snrDb, snrDb, 1.0};
    const ConfigPtr ptr = std::make_shared<const SimConfig>(std::move(copy));
    MonteCarloRunner runner(ptr);
    return runner.runPoint(0);
}

TEST(AdaptiveLink, GoldenData) {
    json golden;
    {
        std::ifstream in(sourcePath("tests/golden/run_adaptive.json"));
        ASSERT_TRUE(in.good());
        in >> golden;
    }
    const std::vector<std::string> names = {
        "run_adaptive_awgn_d0", "run_adaptive_default_epa", "run_adaptive_demo_d0",
        "run_adaptive_demo_d1", "run_adaptive_demo_d10", "run_adaptive_demo_d2",
        "run_adaptive_perfect_unbiased", "run_adaptive_small_packets"};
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

TEST(AdaptiveLink, AwgnUsesTheRightModulation) {
    SimConfig cfg = adaptiveBase();
    cfg.channel.type = "awgn";

    const PointResult at21 = runSingle(cfg, 21.0);
    EXPECT_EQ(at21.metrics.frames, 20);
    EXPECT_EQ(at21.usage[0], 20);
    EXPECT_EQ(at21.usage[1], 0);
    EXPECT_EQ(at21.usage[2], 0);

    const PointResult at23 = runSingle(cfg, 23.0);
    EXPECT_EQ(at23.metrics.frames, 20);
    EXPECT_EQ(at23.usage[0], 1);
    EXPECT_EQ(at23.usage[1], 19);
    EXPECT_EQ(at23.usage[2], 0);

    const PointResult at29 = runSingle(cfg, 29.0);
    EXPECT_EQ(at29.metrics.frames, 20);
    EXPECT_EQ(at29.usage[0], 1);
    EXPECT_EQ(at29.usage[1], 0);
    EXPECT_EQ(at29.usage[2], 19);
}

TEST(AdaptiveLink, SameSeedSameResult) {
    SimConfig cfg = adaptiveBase();
    cfg.channel.type = "tdl";
    cfg.channel.pdp = "EPA";
    cfg.channel.dopplerHz = 70.0;
    cfg.channel.rho = -1.0;
    cfg.receiver.estimator = "ls_linear";
    cfg.receiver.noiseVariance = "null_bins";
    cfg.sweep.snrDb = {25.0, 25.0, 1.0};
    const ConfigPtr ptr = std::make_shared<const SimConfig>(cfg);

    const PointResult first = MonteCarloRunner(ptr).runPoint(0);
    const PointResult second = MonteCarloRunner(ptr).runPoint(0);
    EXPECT_DOUBLE_EQ(first.snrDb, second.snrDb);
    EXPECT_EQ(first.metrics.frames, second.metrics.frames);
    EXPECT_EQ(first.metrics.bits, second.metrics.bits);
    EXPECT_EQ(first.metrics.bitErrors, second.metrics.bitErrors);
    EXPECT_EQ(first.metrics.packets, second.metrics.packets);
    EXPECT_EQ(first.metrics.packetErrors, second.metrics.packetErrors);
    EXPECT_EQ(first.metrics.goodPayloadBits, second.metrics.goodPayloadBits);
    EXPECT_EQ(first.metrics.switches, second.metrics.switches);
    for (int i = 0; i < kNumModulations; ++i) {
        EXPECT_EQ(first.usage[static_cast<std::size_t>(i)],
                  second.usage[static_cast<std::size_t>(i)])
            << "usage " << i;
    }
}

}  // namespace
}  // namespace ofdm
