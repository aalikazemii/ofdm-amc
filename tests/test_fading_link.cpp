// Unit tests for complete fading links through MonteCarloRunner.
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

ConfigPtr makeConfig(const std::string& profile, double dopplerHz, double rho,
                     const std::string& estimator, const std::string& equalizer,
                     const std::string& noiseVariance, Modulation modulation, double snrDb,
                     std::uint64_t seed, int frames) {
    SimConfig cfg;
    cfg.profile = "fading-test";
    cfg.seed = seed;
    cfg.channel.type = "tdl";
    cfg.channel.pdp = profile;
    cfg.channel.dopplerHz = dopplerHz;
    cfg.channel.rho = rho;
    cfg.receiver.estimator = estimator;
    cfg.receiver.equalizer = equalizer;
    cfg.receiver.noiseVariance = noiseVariance;
    cfg.la.policy = "fixed";
    cfg.la.fixedModulation = modulation;
    cfg.sweep.snrDb = {snrDb, snrDb, 1.0};
    cfg.sweep.minPacketErrors = 1;
    cfg.sweep.minFrames = frames;
    cfg.sweep.maxFrames = frames;
    return std::make_shared<const SimConfig>(std::move(cfg));
}

PointResult runPoint(const ConfigPtr& cfg) {
    MonteCarloRunner runner(cfg);
    return runner.runPoint(0);
}

void expectRelative(double actual, double expected, double tolerance, const std::string& label) {
    const double scale = std::max(1.0, std::abs(expected));
    EXPECT_LE(std::abs(actual - expected) / scale, tolerance)
        << label << " actual=" << actual << " expected=" << expected;
}

TEST(FadingLink, NoErrorsWithoutNoise) {
    const std::string profiles[2] = {"EPA", "EVA"};
    const Modulation modulations[3] = {Modulation::QPSK, Modulation::QAM16, Modulation::QAM64};
    for (const std::string& profile : profiles) {
        for (const Modulation modulation : modulations) {
            const ConfigPtr cfg =
                makeConfig(profile, 70.0, -1.0, "perfect", "zf", "genie", modulation, 300.0,
                           20261226, 200);
            const PointResult result = runPoint(cfg);
            EXPECT_EQ(result.metrics.frames, 200) << profile << " " << toString(modulation);
            EXPECT_EQ(result.metrics.bitErrors, 0) << profile << " " << toString(modulation);
        }
    }
}

TEST(FadingLink, InterpolationErrorOnEva) {
    const ConfigPtr eva = makeConfig("EVA", 0.0, 0.0, "ls_linear", "zf", "genie", Modulation::QAM64,
                                     300.0, 20261226, 200);
    const PointResult evaResult = runPoint(eva);
    const double evaBer = evaResult.metrics.ber();
    EXPECT_GE(evaBer, 1e-3);
    EXPECT_LE(evaBer, 3e-2);

    const ConfigPtr epa = makeConfig("EPA", 0.0, 0.0, "ls_linear", "zf", "genie", Modulation::QAM64,
                                     300.0, 20261226, 200);
    const PointResult epaResult = runPoint(epa);
    const double epaBer = epaResult.metrics.ber();
    EXPECT_LT(epaBer, 1e-4);
}

TEST(FadingLink, QpskBerPerfectCsi) {
    const ConfigPtr cfg = makeConfig("EVA", 0.0, 0.0, "perfect", "zf", "genie", Modulation::QPSK,
                                     10.0, 20261226, 5000);
    const PointResult result = runPoint(cfg);
    EXPECT_NEAR(result.metrics.ber(), 0.043565, 0.1 * 0.043565);
}

TEST(FadingLink, QpskBerLs) {
    const ConfigPtr cfg = makeConfig("EVA", 0.0, 0.0, "ls_linear", "zf", "null_bins",
                                     Modulation::QPSK, 10.0, 20261226, 5000);
    const PointResult result = runPoint(cfg);
    EXPECT_NEAR(result.metrics.ber(), 0.070713, 0.1 * 0.070713);
}

TEST(FadingLink, SameChannelForBothReceivers) {
    const double snrs[2] = {10.0, 20.0};
    for (const double snr : snrs) {
        const ConfigPtr perfect = makeConfig("EVA", 0.0, 0.0, "perfect", "zf", "genie",
                                             Modulation::QPSK, snr, 20261226, 500);
        const ConfigPtr ls = makeConfig("EVA", 0.0, 0.0, "ls_linear", "zf", "null_bins",
                                        Modulation::QPSK, snr, 20261226, 500);
        const PointResult perfectResult = runPoint(perfect);
        const PointResult lsResult = runPoint(ls);
        EXPECT_EQ(perfectResult.metrics.frames, lsResult.metrics.frames);
        EXPECT_GT(lsResult.metrics.bitErrors, perfectResult.metrics.bitErrors)
            << "at " << snr << " dB";
    }
}

TEST(FadingLink, GoldenData) {
    json golden;
    {
        std::ifstream in(sourcePath("tests/golden/run_fading.json"));
        ASSERT_TRUE(in.good());
        in >> golden;
    }
    const std::vector<std::string> names = {
        "run_fading_perfect_zf_qpsk", "run_fading_ls_zf_16qam",
        "run_fading_ls_mmse_16qam", "run_fading_ls_unbiased_64qam",
        "run_fading_default_epa", "run_fading_default_eva"};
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
            expectRelative(actual.metrics.goodputBps(derived.tFrameS),
                           expected.at("goodput_bps").get<double>(), 1e-9, label + " goodput_bps");
            expectRelative(actual.metrics.spectralEfficiency(derived.tFrameS, derived.occupiedBwHz),
                           expected.at("spectral_efficiency").get<double>(), 1e-9,
                           label + " spectral_efficiency");
            const Interval interval = wilsonInterval(actual.metrics.packetErrors, actual.metrics.packets);
            expectRelative(interval.low, expected.at("per_ci_low").get<double>(), 1e-9, label + " per_ci_low");
            expectRelative(interval.high, expected.at("per_ci_high").get<double>(), 1e-9, label + " per_ci_high");
        }
    }
}

}  // namespace
}  // namespace ofdm
