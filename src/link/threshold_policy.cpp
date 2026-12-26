// Switching thresholds and threshold policy with hysteresis.
#include "ofdm/link/threshold_policy.hpp"

#include <cmath>
#include <stdexcept>

#include "ofdm/link/qam_ber.hpp"

namespace ofdm {
namespace {

constexpr Modulation kModulations[3] = {Modulation::QPSK, Modulation::QAM16, Modulation::QAM64};

}  // namespace

std::array<double, 3> switchingThresholdsDb(double targetPer, double marginDb, int packetBits) {
    if (!std::isfinite(targetPer) || !(targetPer > 0.0) || !(targetPer < 1.0)) {
        throw std::invalid_argument("switchingThresholdsDb: target_per must be in (0, 1)");
    }
    if (packetBits < 1) {
        throw std::invalid_argument("switchingThresholdsDb: packet_bits must be >= 1");
    }
    if (!std::isfinite(marginDb)) {
        throw std::invalid_argument("switchingThresholdsDb: margin_db must be finite");
    }
    const double berTarget =
        -std::expm1(std::log1p(-targetPer) / static_cast<double>(packetBits));
    std::array<double, 3> thresholds{};
    for (std::size_t i = 0; i < thresholds.size(); ++i) {
        thresholds[i] = qamSnrDbForBer(kModulations[i], berTarget) + marginDb;
    }
    return thresholds;
}

ThresholdPolicy::ThresholdPolicy(const ICqiEstimator& cqi, std::array<double, 3> thresholdsDb,
                                 double hysteresisDb)
    : cqi_(cqi), thresholdsDb_(thresholdsDb), hysteresisDb_(hysteresisDb) {
    for (const double t : thresholdsDb_) {
        if (!std::isfinite(t)) {
            throw std::invalid_argument("ThresholdPolicy: thresholds must be finite");
        }
    }
    if (!(thresholdsDb_[0] < thresholdsDb_[1] && thresholdsDb_[1] < thresholdsDb_[2])) {
        throw std::invalid_argument("ThresholdPolicy: thresholds must increase");
    }
    if (!std::isfinite(hysteresisDb_) || hysteresisDb_ < 0.0) {
        throw std::invalid_argument("ThresholdPolicy: hysteresis must be finite and non-negative");
    }
}

void ThresholdPolicy::reset() { state_ = Modulation::QPSK; }

Modulation ThresholdPolicy::select(std::span<const double> postSnr) {
    std::array<double, 3> e{};
    for (std::size_t i = 0; i < e.size(); ++i) {
        e[i] = cqi_.effectiveSnrDb(postSnr, kModulations[i]);
    }
    const int state = modulationIndex(state_);

    // 1. Up: highest modulation above the state meeting T + hysteresis.
    for (int m = 2; m > state; --m) {
        const auto index = static_cast<std::size_t>(m);
        if (e[index] >= thresholdsDb_[index] + hysteresisDb_) {
            state_ = kModulations[index];
            return state_;
        }
    }
    // 2. Stay: the current state still meets its threshold.
    const auto stateIndex = static_cast<std::size_t>(state);
    if (e[stateIndex] >= thresholdsDb_[stateIndex]) return state_;
    // 3. Down: highest modulation below the state meeting its threshold without hysteresis.
    for (int m = state - 1; m >= 0; --m) {
        const auto index = static_cast<std::size_t>(m);
        if (e[index] >= thresholdsDb_[index]) {
            state_ = kModulations[index];
            return state_;
        }
    }
    state_ = Modulation::QPSK;
    return state_;
}

}  // namespace ofdm
