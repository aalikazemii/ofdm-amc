// Compare effective and average SNR quality measures and count outage frames.
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>

#include "ofdm/core/config.hpp"
#include "ofdm/core/types.hpp"
#include "ofdm/link/effective_snr_estimator.hpp"
#include "ofdm/link/icqi_estimator.hpp"
#include "ofdm/link/ilink_adaptation_policy.hpp"
#include "ofdm/link/threshold_policy.hpp"
#include "ofdm/sim/link_simulator.hpp"
#include "../../../src/sim/stage_factory.hpp"

namespace {

using namespace ofdm;

class MeanSnrEstimator final : public ICqiEstimator {
public:
    double effectiveSnrDb(std::span<const double> postSnr, Modulation) const override {
        if (postSnr.empty()) {
            throw std::invalid_argument("MeanSnrEstimator::effectiveSnrDb: no values");
        }
        double sum = 0.0;
        for (const double value : postSnr) sum += value;
        return 10.0 * std::log10(sum / static_cast<double>(postSnr.size()));
    }
};

class OutageCountingPolicy final : public ILinkAdaptationPolicy {
public:
    OutageCountingPolicy(std::unique_ptr<ILinkAdaptationPolicy> inner,
                         const ICqiEstimator& effectiveCqi, double qpskThresholdDb,
                         std::int64_t* outageFrames)
        : inner_(std::move(inner)),
          effectiveCqi_(effectiveCqi),
          qpskThresholdDb_(qpskThresholdDb),
          outageFrames_(outageFrames) {}

    void reset() override { inner_->reset(); }

    Modulation select(std::span<const double> postSnr) override {
        const double effective =
            effectiveCqi_.effectiveSnrDb(postSnr, Modulation::QPSK);
        if (effective < qpskThresholdDb_) ++*outageFrames_;
        return inner_->select(postSnr);
    }

private:
    std::unique_ptr<ILinkAdaptationPolicy> inner_;
    const ICqiEstimator& effectiveCqi_;
    double qpskThresholdDb_;
    std::int64_t* outageFrames_;
};

void printRow(const char* quality, double snrDb, const LinkMetrics& metrics,
              double goodputBps, double outage) {
    std::printf("%s,%.17g,%lld,%lld,%lld,%.17g,%.17g,%lld,%.17g\n", quality, snrDb,
                static_cast<long long>(metrics.frames),
                static_cast<long long>(metrics.packets),
                static_cast<long long>(metrics.packetErrors), metrics.per(),
                goodputBps, static_cast<long long>(metrics.switches), outage);
}

void runStudy(const SimConfig& cfg) {
    const std::vector<double> points = snrPoints(cfg);
    std::printf(
        "quality,snr_db,frames,packets,packet_errors,per,goodput_bps,"
        "modulation_changes,outage\n");
    const double tFrameS = derive(cfg).tFrameS;
    const double qpskThresholdDb =
        switchingThresholdsDb(cfg.la.targetPer, 0.0, cfg.packet.packetBits())[0];
    const EffectiveSnrEstimator effectiveCqi;
    const std::array<double, 3> thresholds =
        switchingThresholdsDb(cfg.la.targetPer, cfg.la.marginDb, cfg.packet.packetBits());
    const ConfigPtr shared = std::make_shared<const SimConfig>(cfg);

    for (const char* quality : {"effective", "mean"}) {
        const bool useMean = std::string(quality) == "mean";
        for (std::size_t p = 0; p < points.size(); ++p) {
            const double snrDb = points[p];
            Stages stages = makeStages(*shared, snrDb);
            if (useMean) {
                stages.policy.reset();
                stages.cqi = std::make_unique<MeanSnrEstimator>();
                stages.policy = std::make_unique<ThresholdPolicy>(
                    *stages.cqi, thresholds, cfg.la.hysteresisDb);
            }
            std::int64_t outageFrames = 0;
            stages.policy = std::make_unique<OutageCountingPolicy>(
                std::move(stages.policy), effectiveCqi, qpskThresholdDb, &outageFrames);

            LinkSimulator simulator(shared, std::move(stages));
            const PointResult result = simulator.runPoint(snrDb, p);
            const double outage =
                result.metrics.frames > 0
                    ? static_cast<double>(outageFrames) /
                          static_cast<double>(result.metrics.frames)
                    : 0.0;
            printRow(quality, snrDb, result.metrics,
                     result.metrics.goodputBps(tFrameS), outage);
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    try {
        if (argc != 2) {
            std::fprintf(stderr, "usage: adaptation_study CONFIG.json\n");
            return 2;
        }
        const ConfigPtr cfg = loadConfig(argv[1]);
        runStudy(*cfg);
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 2;
    }
}
