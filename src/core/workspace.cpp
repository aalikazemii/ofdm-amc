// Pre-allocated per-frame buffers. Spec: section 5.5, 6.6.
#include "ofdm/core/workspace.hpp"

#include <cstddef>

namespace ofdm {

Workspace::Workspace(const FrameLayout& layout) {
    const auto dataRe = static_cast<std::size_t>(layout.dataRePerFrame());
    const auto grid = static_cast<std::size_t>(layout.nSymbols()) * static_cast<std::size_t>(layout.nFft());
    const auto time = static_cast<std::size_t>(layout.samplesPerFrame());
    const auto hEst = static_cast<std::size_t>(layout.nSymbols()) * static_cast<std::size_t>(layout.nActive());
    const auto nFft = static_cast<std::size_t>(layout.nFft());

    // 6 bits per resource element (64-QAM) sizes the bit buffers.
    txBits_.assign(dataRe * 6, 0);
    rxBits_.assign(dataRe * 6, 0);
    dataSyms_.assign(dataRe, cf64{});
    txGrid_.assign(grid, cf64{});
    txTime_.assign(time, cf64{});
    rxTime_.assign(time, cf64{});
    rxGrid_.assign(grid, cf64{});
    hEst_.assign(hEst, cf64{});
    xHat_.assign(dataRe, cf64{});
    postSnr_.assign(dataRe, 0.0);
    scratch_.assign(nFft, cf64{});
}

}  // namespace ofdm
