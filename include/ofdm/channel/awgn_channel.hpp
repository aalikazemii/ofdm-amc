// AWGN channel: one path with gain 1 and no delay. The caller adds the noise. Spec: [CH-4], [CH-5], C3.
#pragma once
#include <span>

#include "ofdm/channel/ichannel.hpp"

namespace ofdm {

class AwgnChannel final : public IChannel {
public:
    /// Draws no random numbers.
    void advanceFrame(Rng& rng) override;
    /// Copies x to y. Different sizes raise std::invalid_argument.
    void apply(std::span<const cf64> x, std::span<cf64> y) const override;
    /// Sets every value to 1.
    void frequencyResponse(std::span<cf64> H) const override;
    int maxDelay() const noexcept override;      // 0
};

}  // namespace ofdm
