// Channel model. Spec: [CH-3..5]. Implementation: Phase 2 (WBS 2.5-2.6).
#pragma once
#include <span>

#include "ofdm/core/rng.hpp"
#include "ofdm/core/types.hpp"

namespace ofdm {

class IChannel {
public:
    virtual ~IChannel() = default;
    /// AR(1) evolution of the taps by one frame (no-op for AWGN).
    virtual void advanceFrame(Rng& rng) = 0;
    /// y[n] = sum_l h_l x[n - d_l], zero initial state per frame. Noise is added separately.
    virtual void apply(std::span<const cf64> x, std::span<cf64> y) const = 0;
    /// H[k] = sum_l h_l exp(-j 2 pi k d_l / N), k = 0..N-1 (plain, non-unitary DFT of the taps).
    virtual void frequencyResponse(std::span<cf64> H) const = 0;
    virtual int maxDelay() const noexcept = 0;
};

}  // namespace ofdm
