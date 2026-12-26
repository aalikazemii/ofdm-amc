// Switching thresholds and threshold policy with hysteresis. Spec: [LA-1], [LA-2], [LA-4].
#pragma once

#include <array>
#include <span>

#include "ofdm/core/types.hpp"
#include "ofdm/link/icqi_estimator.hpp"
#include "ofdm/link/ilink_adaptation_policy.hpp"

namespace ofdm {

/// Switching thresholds in dB for QPSK, 16-QAM, 64-QAM. Spec: [LA-1], [LA-2].
/// BER_t = 1 - (1 - targetPer)^(1/packetBits);  T_M = qamSnrDbForBer(M, BER_t) + marginDb
std::array<double, 3> switchingThresholdsDb(double targetPer, double marginDb, int packetBits);

/// Decision rule with hysteresis. Spec: [LA-4].
class ThresholdPolicy final : public ILinkAdaptationPolicy {
public:
    /// The estimator must live longer than this object.
    ThresholdPolicy(const ICqiEstimator& cqi, std::array<double, 3> thresholdsDb, double hysteresisDb);
    void reset() override;                                        // state <- QPSK
    Modulation select(std::span<const double> postSnr) override;  // new state

private:
    const ICqiEstimator& cqi_;
    std::array<double, 3> thresholdsDb_;
    double hysteresisDb_;
    Modulation state_ = Modulation::QPSK;
};

}  // namespace ofdm
