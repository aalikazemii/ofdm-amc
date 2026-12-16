// LinkSimulator dependency-injection constructor. Spec: section 6.7.
#include "ofdm/sim/link_simulator.hpp"

#include <stdexcept>
#include <string>
#include <utility>

namespace ofdm {
namespace {

template <typename T>
void requireStage(const T& stage, const char* name) {
    if (!stage) throw std::invalid_argument(std::string("LinkSimulator: missing stage '") + name + "'");
}

}  // namespace

LinkSimulator::LinkSimulator(ConfigPtr cfg, Stages stages)
    : cfg_(std::move(cfg)), stages_(std::move(stages)) {
    if (!cfg_) throw std::invalid_argument("LinkSimulator: missing stage 'config'");
    for (int i = 0; i < kNumModulations; ++i) {
        if (!stages_.modulators[static_cast<std::size_t>(i)]) {
            throw std::invalid_argument("LinkSimulator: missing stage 'modulator[" + std::to_string(i) + "]'");
        }
    }
    requireStage(stages_.ofdmTx, "ofdmTx");
    requireStage(stages_.ofdmRx, "ofdmRx");
    requireStage(stages_.channel, "channel");
    requireStage(stages_.estimator, "estimator");
    requireStage(stages_.noiseEstimator, "noiseEstimator");
    requireStage(stages_.equalizer, "equalizer");
    requireStage(stages_.cqi, "cqi");
    requireStage(stages_.policy, "policy");
}

}  // namespace ofdm
