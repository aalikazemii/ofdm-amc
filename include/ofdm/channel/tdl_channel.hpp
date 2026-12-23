// Fading channel with delayed paths, constant during a frame. Spec: [CH-3], [CH-4], [CH-5].
#pragma once
#include <cstddef>
#include <span>
#include <vector>

#include "ofdm/channel/ichannel.hpp"
#include "ofdm/channel/pdp.hpp"
#include "ofdm/core/rng.hpp"
#include "ofdm/core/types.hpp"

namespace ofdm {

class TdlChannel final : public IChannel {
public:
    /// rho: correlation of the gains from one frame to the next, -1 <= rho <= 1.
    /// Raises std::invalid_argument for an invalid profile or rho.
    TdlChannel(const PowerDelayProfile& profile, double rho);

    /// The first call draws the gains of frame 0, every later call applies [CH-3].
    void advanceFrame(Rng& rng) override;
    /// Different sizes raise std::invalid_argument.
    void apply(std::span<const cf64> x, std::span<cf64> y) const override;
    void frequencyResponse(std::span<cf64> H) const override;
    int maxDelay() const noexcept override;

private:
    PowerDelayProfile profile_;
    std::vector<cf64> gains_;
    double rho_ = 0.0;
    bool initialized_ = false;
};

}  // namespace ofdm
