// OFDM receiver implementation. Spec: [OFDM-3], [GRID-3].
#include "ofdm/phy/ofdm_demodulator.hpp"

#include <cstddef>
#include <stdexcept>

#include "ofdm/dsp/pocketfft_engine.hpp"

namespace ofdm {

OfdmDemodulator::OfdmDemodulator(const FrameLayout& layout)
    : layout_(layout), engine_(makeFftEngine(static_cast<std::size_t>(layout.nFft()))) {}

void OfdmDemodulator::demodulate(std::span<const cf64> timeSignal, std::span<cf64> grid) const {
    const auto nFft = static_cast<std::size_t>(layout_.nFft());
    const auto nSymbols = static_cast<std::size_t>(layout_.nSymbols());
    const auto nCp = static_cast<std::size_t>(layout_.cpLen());
    const auto samplesPerSymbol = nFft + nCp;
    if (timeSignal.size() != static_cast<std::size_t>(layout_.samplesPerFrame()) ||
        grid.size() != nSymbols * nFft) {
        throw std::invalid_argument(
            "OfdmDemodulator::demodulate requires samplesPerFrame() time values and nSymbols * nFft grid values");
    }

    for (std::size_t m = 0; m < nSymbols; ++m) {
        const std::size_t inStart = m * samplesPerSymbol + nCp;
        const std::size_t outStart = m * nFft;
        engine_->forward(timeSignal.subspan(inStart, nFft), grid.subspan(outStart, nFft));
    }
}

void extractData(const FrameLayout& layout, std::span<const cf64> grid, std::span<cf64> dataSyms) {
    const auto nFft = static_cast<std::size_t>(layout.nFft());
    const auto nSymbols = static_cast<std::size_t>(layout.nSymbols());
    const auto dataCount = static_cast<std::size_t>(layout.dataRePerFrame());
    if (grid.size() != nSymbols * nFft || dataSyms.size() != dataCount) {
        throw std::invalid_argument(
            "extractData requires nSymbols * nFft grid values and dataRePerFrame() data symbols");
    }

    const auto& active = layout.activeBins();
    const auto& dataPos = layout.dataPositions();
    const std::size_t dataPerSymbol = dataPos.size();
    for (std::size_t m = 0; m < nSymbols; ++m) {
        const std::size_t row = m * nFft;
        for (std::size_t d = 0; d < dataPerSymbol; ++d) {
            const auto bin = static_cast<std::size_t>(
                active[static_cast<std::size_t>(dataPos[d])]);
            dataSyms[m * dataPerSymbol + d] = grid[row + bin];
        }
    }
}

}  // namespace ofdm
