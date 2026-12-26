// Exact AWGN bit error rate of Gray-mapped square QAM and its inverse. Spec: [R-1], [LA-1], [LA-2].
#pragma once

#include "ofdm/core/types.hpp"

namespace ofdm {

/// f_M: exact bit error rate of Gray-mapped square QAM in AWGN. Spec: [R-1].
/// Negative or NaN: std::invalid_argument. Infinity is allowed and gives 0.
double qamBer(Modulation m, double snrLinear);

/// Inverse of qamBer, in dB, always between -30 and 50. Negative or NaN: std::invalid_argument.
double qamSnrDbForBer(Modulation m, double ber);

}  // namespace ofdm
