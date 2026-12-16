// Pre-allocated per-frame buffers: zero allocations in the hot loop.
#pragma once
#include <cstdint>
#include <span>
#include <vector>

#include "ofdm/core/types.hpp"
#include "ofdm/phy/frame_layout.hpp"

namespace ofdm {

/// All buffers one frame needs, sized once from the FrameLayout for the largest constellation.
/// Use one Workspace per thread (or per SNR point). Spans stay valid for the Workspace's lifetime.
class Workspace {
public:
    explicit Workspace(const FrameLayout& layout);
    Workspace(const Workspace&) = delete;
    Workspace& operator=(const Workspace&) = delete;
    Workspace(Workspace&&) noexcept = default;
    Workspace& operator=(Workspace&&) noexcept = default;

    std::span<std::uint8_t> txBits() noexcept { return txBits_; }    // dataRePerFrame * 6
    std::span<std::uint8_t> rxBits() noexcept { return rxBits_; }    // dataRePerFrame * 6
    std::span<cf64> dataSymbols() noexcept { return dataSyms_; }     // dataRePerFrame
    std::span<cf64> txGrid() noexcept { return txGrid_; }            // nSym * nFft
    std::span<cf64> txTime() noexcept { return txTime_; }            // samplesPerFrame
    std::span<cf64> rxTime() noexcept { return rxTime_; }            // samplesPerFrame
    std::span<cf64> rxGrid() noexcept { return rxGrid_; }            // nSym * nFft
    std::span<cf64> channelEstimate() noexcept { return hEst_; }     // nSym * nActive
    std::span<cf64> equalized() noexcept { return xHat_; }           // dataRePerFrame
    std::span<double> postSnr() noexcept { return postSnr_; }        // dataRePerFrame
    std::span<cf64> fftScratch() noexcept { return scratch_; }       // nFft

private:
    Bits txBits_, rxBits_;
    CVec dataSyms_, txGrid_, txTime_, rxTime_, rxGrid_, hEst_, xHat_, scratch_;
    RVec postSnr_;
};

}  // namespace ofdm
