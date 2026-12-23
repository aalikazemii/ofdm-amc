// OFDM receiver: removal of the cyclic prefix and FFT. Spec: [OFDM-3], [GRID-3].
#pragma once
#include <memory>
#include <span>

#include "ofdm/dsp/ifft_engine.hpp"
#include "ofdm/phy/frame_layout.hpp"
#include "ofdm/phy/iofdm.hpp"

namespace ofdm {

class OfdmDemodulator final : public IOfdmDemodulator {
public:
    /// Keeps its own copy of the layout and its own FFT engine for layout.nFft().
    explicit OfdmDemodulator(const FrameLayout& layout);

    /// timeSignal: layout.samplesPerFrame() values; grid: nSymbols * nFft values, else std::invalid_argument.
    void demodulate(std::span<const cf64> timeSignal, std::span<cf64> grid) const override;

private:
    FrameLayout layout_;
    std::unique_ptr<IFftEngine> engine_;
};

/// Copies the data symbols out of a grid, in the order used by IOfdmModulator::buildGrid.
/// grid: nSymbols * nFft values; dataSyms: layout.dataRePerFrame() values, else std::invalid_argument.
void extractData(const FrameLayout& layout, std::span<const cf64> grid, std::span<cf64> dataSyms);

}  // namespace ofdm
