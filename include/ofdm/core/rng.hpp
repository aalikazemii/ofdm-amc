// Deterministic random streams. Spec: C5, C10.
#pragma once
#include <cmath>
#include <cstdint>
#include <random>
#include <span>

#include "ofdm/core/types.hpp"

namespace ofdm {

/// One independent stream per (baseSeed, streamId). Never derive streams as baseSeed + index.
class Rng {
public:
    Rng(std::uint64_t baseSeed, std::uint64_t streamId);

    void bits(std::span<std::uint8_t> out);              // uniform 0/1
    double normal();                                      // N(0, 1)
    void addCawgn(std::span<cf64> x, double variance);    // x += CN(0, variance)   (C5)
    std::mt19937_64& engine() noexcept { return eng_; }

private:
    std::mt19937_64 eng_;
    std::normal_distribution<double> norm_{0.0, 1.0};
};

inline Rng::Rng(std::uint64_t baseSeed, std::uint64_t streamId) {
    std::seed_seq seq{static_cast<std::uint32_t>(baseSeed), static_cast<std::uint32_t>(baseSeed >> 32),
                      static_cast<std::uint32_t>(streamId), static_cast<std::uint32_t>(streamId >> 32)};
    eng_.seed(seq);
}

inline void Rng::bits(std::span<std::uint8_t> out) {
    for (auto& b : out) b = static_cast<std::uint8_t>(eng_() & 1u);
}

inline double Rng::normal() { return norm_(eng_); }

inline void Rng::addCawgn(std::span<cf64> x, double variance) {
    const double s = std::sqrt(variance / 2.0);
    for (auto& v : x) {
        const double re = norm_(eng_);   // two separate statements: evaluation order is defined
        const double im = norm_(eng_);
        v += cf64{s * re, s * im};
    }
}

}  // namespace ofdm
