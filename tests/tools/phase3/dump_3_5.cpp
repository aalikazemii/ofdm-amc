// Print adaptive-modulation reference values and frame traces for comparison with Python.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "../../../src/sim/stage_factory.hpp"
#include "ofdm/core/config.hpp"
#include "ofdm/core/conventions.hpp"
#include "ofdm/core/types.hpp"
#include "ofdm/link/effective_snr_estimator.hpp"
#include "ofdm/link/icqi_estimator.hpp"
#include "ofdm/link/ilink_adaptation_policy.hpp"
#include "ofdm/link/qam_ber.hpp"
#include "ofdm/link/threshold_policy.hpp"
#include "ofdm/phy/imodulator.hpp"
#include "ofdm/sim/link_simulator.hpp"

namespace {

using namespace ofdm;
using json = nlohmann::json;

constexpr Modulation kOrder[3] = {Modulation::QPSK, Modulation::QAM16, Modulation::QAM64};

/// Returns postSnr[modulationIndex(m)] for the policy's effective SNR query.
class PerModulationCqi final : public ICqiEstimator {
public:
    double effectiveSnrDb(std::span<const double> postSnr, Modulation m) const override {
        return postSnr[static_cast<std::size_t>(modulationIndex(m))];
    }
};

class RecordingModulator final : public IModulator {
public:
    RecordingModulator(std::unique_ptr<IModulator> inner, std::vector<int>* modulations)
        : inner_(std::move(inner)), modulations_(modulations) {}

    Modulation modulation() const noexcept override { return inner_->modulation(); }

    void map(std::span<const std::uint8_t> bits, std::span<cf64> syms) const override {
        modulations_->push_back(static_cast<int>(modulation()));
        inner_->map(bits, syms);
    }

    void demapHard(std::span<const cf64> syms, std::span<std::uint8_t> bits) const override {
        inner_->demapHard(syms, bits);
    }

private:
    std::unique_ptr<IModulator> inner_;
    std::vector<int>* modulations_;
};

class RecordingPolicy final : public ILinkAdaptationPolicy {
public:
    RecordingPolicy(std::unique_ptr<ILinkAdaptationPolicy> inner, const ICqiEstimator& cqi,
                    std::vector<std::array<double, 3>>* qualities)
        : inner_(std::move(inner)), cqi_(cqi), qualities_(qualities) {}

    void reset() override { inner_->reset(); }

    Modulation select(std::span<const double> postSnr) override {
        std::array<double, 3> effective{};
        for (std::size_t i = 0; i < effective.size(); ++i) {
            effective[i] = cqi_.effectiveSnrDb(postSnr, kOrder[i]);
        }
        qualities_->push_back(effective);
        return inner_->select(postSnr);
    }

private:
    std::unique_ptr<ILinkAdaptationPolicy> inner_;
    const ICqiEstimator& cqi_;
    std::vector<std::array<double, 3>>* qualities_;
};

void dumpValues(const json& golden) {
    for (std::size_t i = 0; i < golden.at("ber").size(); ++i) {
        const auto& entry = golden.at("ber").at(i);
        const auto m = static_cast<Modulation>(entry.at("modulation").get<int>());
        const double snrLinear = conv::dbToLin(entry.at("snr_db").get<double>());
        const double value = std::log10(qamBer(m, snrLinear));
        std::printf("ber %d %zu %.17g\n", static_cast<int>(m), i, value);
    }
    for (std::size_t i = 0; i < golden.at("inverse").size(); ++i) {
        const auto& entry = golden.at("inverse").at(i);
        const auto m = static_cast<Modulation>(entry.at("modulation").get<int>());
        const double value = qamSnrDbForBer(m, entry.at("ber").get<double>());
        std::printf("inverse %d %zu %.17g\n", static_cast<int>(m), i, value);
    }
    for (std::size_t i = 0; i < golden.at("thresholds").size(); ++i) {
        const auto& entry = golden.at("thresholds").at(i);
        const std::array<double, 3> thresholds =
            switchingThresholdsDb(entry.at("target_per").get<double>(),
                                  entry.at("margin_db").get<double>(),
                                  entry.at("packet_bits").get<int>());
        std::printf("threshold %zu %.17g %.17g %.17g\n", i, thresholds[0], thresholds[1],
                    thresholds[2]);
    }
    const EffectiveSnrEstimator estimator;
    for (const auto& entry : golden.at("effective")) {
        const std::string name = entry.at("name").get<std::string>();
        const std::vector<double> values = entry.at("snr").get<std::vector<double>>();
        std::array<double, 3> effective{};
        for (std::size_t i = 0; i < effective.size(); ++i) {
            effective[i] = estimator.effectiveSnrDb(values, kOrder[i]);
        }
        std::printf("effective %s %.17g %.17g %.17g\n", name.c_str(), effective[0], effective[1],
                    effective[2]);
    }
    const PerModulationCqi cqi;
    for (const auto& entry : golden.at("policy")) {
        const std::string name = entry.at("name").get<std::string>();
        const std::array<double, 3> thresholds =
            entry.at("thresholds_db").get<std::array<double, 3>>();
        const double hysteresis = entry.at("hysteresis_db").get<double>();
        ThresholdPolicy policy(cqi, thresholds, hysteresis);
        policy.reset();
        const auto& rows = entry.at("effective_db");
        for (std::size_t i = 0; i < rows.size(); ++i) {
            const std::array<double, 3> values = rows.at(i).get<std::array<double, 3>>();
            const auto decision = static_cast<int>(policy.select(values));
            std::printf("policy %s %zu %d\n", name.c_str(), i, decision);
        }
    }
}

void dumpConfig(const std::string& path) {
    const ConfigPtr cfg = loadConfig(path);
    const std::string name = cfg->profile;
    const std::vector<double> points = snrPoints(*cfg);
    for (std::size_t p = 0; p < points.size(); ++p) {
        const double snrDb = points[p];
        Stages stages = makeStages(*cfg, snrDb);
        const ICqiEstimator& cqi = *stages.cqi;
        std::vector<int> modulations;
        std::vector<std::array<double, 3>> qualities;
        for (int i = 0; i < kNumModulations; ++i) {
            const auto index = static_cast<std::size_t>(i);
            stages.modulators[index] = std::make_unique<RecordingModulator>(
                std::move(stages.modulators[index]), &modulations);
        }
        stages.policy =
            std::make_unique<RecordingPolicy>(std::move(stages.policy), cqi, &qualities);

        LinkSimulator simulator(cfg, std::move(stages));
        const PointResult result = simulator.runPoint(snrDb, p);
        const auto frames = static_cast<std::size_t>(result.metrics.frames);
        if (modulations.size() != frames || qualities.size() != frames) {
            throw std::runtime_error("frame trace length does not match the simulated frames");
        }
        for (std::size_t frame = 0; frame < frames; ++frame) {
            std::printf("frame %s %zu %zu %d\n", name.c_str(), p, frame, modulations[frame]);
            const auto& quality = qualities[frame];
            std::printf("quality %s %zu %zu %.17g %.17g %.17g\n", name.c_str(), p, frame,
                        std::min(quality[0], 30.0), std::min(quality[1], 30.0),
                        std::min(quality[2], 30.0));
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    try {
        if (argc < 4 || std::string(argv[1]) != "values") {
            std::fprintf(stderr, "usage: dump_3_5 values <golden.json> <config.json> ...\n");
            return 2;
        }
        std::ifstream in(argv[2]);
        if (!in) throw std::runtime_error(std::string("cannot open input file '") + argv[2] + "'");
        json golden;
        in >> golden;
        dumpValues(golden);
        for (int i = 3; i < argc; ++i) dumpConfig(argv[i]);
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 2;
    }
}
