// One-tap equalisers. Spec: [EQ-1..4].
#pragma once
#include <span>

#include "ofdm/core/types.hpp"
#include "ofdm/rx/iequalizer.hpp"

namespace ofdm {

class ZfEqualizer final : public IEqualizer {
public:
    /// A floor <= 0 raises std::invalid_argument.
    explicit ZfEqualizer(double floor);
    void equalize(std::span<const cf64> Y, std::span<const cf64> H, double noiseVar,
                  std::span<cf64> xHat, std::span<double> postSnr) const override;

private:
    double floor_;
};

class MmseEqualizer final : public IEqualizer {
public:
    /// A floor <= 0 raises std::invalid_argument.
    MmseEqualizer(bool unbiased, double floor);
    void equalize(std::span<const cf64> Y, std::span<const cf64> H, double noiseVar,
                  std::span<cf64> xHat, std::span<double> postSnr) const override;

private:
    bool unbiased_;
    double floor_;
};

}  // namespace ofdm
