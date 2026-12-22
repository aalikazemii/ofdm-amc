// OFDM transmitter: resource grid, IFFT and cyclic prefix. Spec: [GRID-3], [OFDM-1], [OFDM-2].
#pragma once
#include <memory>
#include <span>

#include "ofdm/dsp/ifft_engine.hpp"
#include "ofdm/phy/frame_layout.hpp"
#include "ofdm/phy/iofdm.hpp"

namespace ofdm {

class OfdmModulator final : public IOfdmModulator {
public:
    /// Keeps its own copy of the layout and its own FFT engine for layout.nFft().
    explicit OfdmModulator(const FrameLayout& layout);

    /// dataSyms: layout.dataRePerFrame() values; grid: nSymbols * nFft values, else std::invalid_argument.
    void buildGrid(std::span<const cf64> dataSyms, std::span<cf64> grid) const override;
    /// grid: nSymbols * nFft values; timeSignal: layout.samplesPerFrame() values, else std::invalid_argument.
    void modulate(std::span<const cf64> grid, std::span<cf64> timeSignal) const override;

private:
    FrameLayout layout_;
    std::unique_ptr<IFftEngine> engine_;
};

}  // namespace ofdm
