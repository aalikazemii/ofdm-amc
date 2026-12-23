// Fading channel implementation. Spec: [CH-3], [CH-4], [CH-5].
#include "ofdm/channel/tdl_channel.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <stdexcept>

namespace ofdm {
namespace {

void validateProfile(const PowerDelayProfile& profile) {
    if (profile.delays.empty()) throw std::invalid_argument("TdlChannel profile must not be empty");
    if (profile.delays.size() != profile.powers.size()) {
        throw std::invalid_argument("TdlChannel delays and powers must have the same size");
    }
    double total = 0.0;
    for (std::size_t l = 0; l < profile.delays.size(); ++l) {
        if (profile.delays[l] < 0) throw std::invalid_argument("TdlChannel delay must not be negative");
        if (l > 0 && profile.delays[l] <= profile.delays[l - 1]) {
            throw std::invalid_argument("TdlChannel delays must be strictly increasing");
        }
        if (profile.powers[l] < 0.0) throw std::invalid_argument("TdlChannel power must not be negative");
        total += profile.powers[l];
    }
    if (!(std::abs(total - 1.0) <= 1e-9)) {
        throw std::invalid_argument("TdlChannel powers must sum to 1");
    }
}

void validateRho(double rho) {
    if (!std::isfinite(rho) || rho < -1.0 || rho > 1.0) {
        throw std::invalid_argument("TdlChannel rho must be finite and in [-1, 1]");
    }
}

}  // namespace

TdlChannel::TdlChannel(const PowerDelayProfile& profile, double rho)
    : profile_(profile), gains_(profile_.delays.size(), cf64{0.0, 0.0}), rho_(rho) {
    validateProfile(profile_);
    validateRho(rho_);
}

void TdlChannel::advanceFrame(Rng& rng) {
    const double alpha = std::sqrt(1.0 - rho_ * rho_);
    for (std::size_t l = 0; l < profile_.delays.size(); ++l) {
        const double scale = std::sqrt(profile_.powers[l] / 2.0);
        const double re = rng.normal();
        const double im = rng.normal();
        const cf64 innovation{scale * re, scale * im};
        if (!initialized_) {
            gains_[l] = innovation;
        } else {
            gains_[l] = rho_ * gains_[l] + alpha * innovation;
        }
    }
    initialized_ = true;
}

void TdlChannel::apply(std::span<const cf64> x, std::span<cf64> y) const {
    if (x.size() != y.size()) {
        throw std::invalid_argument("TdlChannel::apply requires input and output of equal size");
    }
    if (!initialized_) throw std::logic_error("TdlChannel::apply called before advanceFrame");

    const std::size_t size = x.size();
    const std::size_t taps = profile_.delays.size();
    for (std::size_t n = 0; n < size; ++n) {
        cf64 sum{0.0, 0.0};
        for (std::size_t l = 0; l < taps; ++l) {
            const auto delay = static_cast<std::size_t>(profile_.delays[l]);
            if (n >= delay) sum += gains_[l] * x[n - delay];
        }
        y[n] = sum;
    }
}

void TdlChannel::frequencyResponse(std::span<cf64> H) const {
    if (!initialized_) throw std::logic_error("TdlChannel::frequencyResponse called before advanceFrame");

    const std::size_t bins = H.size();
    const std::size_t taps = profile_.delays.size();
    constexpr double kTwoPi = 2.0 * std::numbers::pi;
    for (std::size_t k = 0; k < bins; ++k) {
        cf64 sum{0.0, 0.0};
        for (std::size_t l = 0; l < taps; ++l) {
            const auto delay = static_cast<std::uint64_t>(profile_.delays[l]);
            const std::uint64_t remainder =
                (static_cast<std::uint64_t>(k) * delay) % static_cast<std::uint64_t>(bins);
            const double angle =
                -kTwoPi * static_cast<double>(remainder) / static_cast<double>(bins);
            sum += gains_[l] * cf64{std::cos(angle), std::sin(angle)};
        }
        H[k] = sum;
    }
}

int TdlChannel::maxDelay() const noexcept { return profile_.maxDelay(); }

}  // namespace ofdm
