// One-tap equaliser implementations. Spec: [EQ-1..4].
#include "ofdm/rx/equalizers.hpp"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <span>
#include <stdexcept>

namespace ofdm {
namespace {

void validateFloor(double floor) {
    if (!(floor > 0.0) || !std::isfinite(floor)) {
        throw std::invalid_argument("Equalizer requires a finite floor > 0");
    }
}

void validateBuffers(std::span<const cf64> Y, std::span<const cf64> H, double noiseVar,
                     std::span<cf64> xHat, std::span<double> postSnr) {
    if (Y.size() != H.size() || Y.size() != xHat.size() || Y.size() != postSnr.size()) {
        throw std::invalid_argument("Equalizer requires buffers of equal size");
    }
    if (!std::isfinite(noiseVar) || noiseVar < 0.0) {
        throw std::invalid_argument("Equalizer requires a finite non-negative noise variance");
    }
}

}  // namespace

ZfEqualizer::ZfEqualizer(double floor) : floor_(floor) { validateFloor(floor_); }

void ZfEqualizer::equalize(std::span<const cf64> Y, std::span<const cf64> H, double noiseVar,
                           std::span<cf64> xHat, std::span<double> postSnr) const {
    validateBuffers(Y, H, noiseVar, xHat, postSnr);
    const double noiseFloor = std::max(noiseVar, 1e-30);
    for (std::size_t k = 0; k < Y.size(); ++k) {
        const double p = std::norm(H[k]);
        const double pFloor = std::max(p, floor_);
        xHat[k] = std::conj(H[k]) * Y[k] / pFloor;
        postSnr[k] = p / noiseFloor;
    }
}

MmseEqualizer::MmseEqualizer(bool unbiased, double floor)
    : unbiased_(unbiased), floor_(floor) {
    validateFloor(floor_);
}

void MmseEqualizer::equalize(std::span<const cf64> Y, std::span<const cf64> H, double noiseVar,
                             std::span<cf64> xHat, std::span<double> postSnr) const {
    validateBuffers(Y, H, noiseVar, xHat, postSnr);
    const double noiseFloor = std::max(noiseVar, 1e-30);
    for (std::size_t k = 0; k < Y.size(); ++k) {
        const double p = std::norm(H[k]);
        const double pFloor = std::max(p, floor_);
        const double d = std::max(p + noiseVar, floor_);
        const cf64 mmse = std::conj(H[k]) * Y[k] / d;
        if (unbiased_) {
            xHat[k] = (mmse * d) / pFloor;
        } else {
            xHat[k] = mmse;
        }
        postSnr[k] = p / noiseFloor;
    }
}

}  // namespace ofdm
