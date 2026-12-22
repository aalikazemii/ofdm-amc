// OFDM transmitter implementation. Spec: [GRID-3], [OFDM-1], [OFDM-2].
#include "ofdm/phy/ofdm_modulator.hpp"

#include <algorithm>
#include <cstddef>
#include <stdexcept>

#include "ofdm/dsp/pocketfft_engine.hpp"

namespace ofdm {

OfdmModulator::OfdmModulator(const FrameLayout& layout)
    : layout_(layout), engine_(makeFftEngine(static_cast<std::size_t>(layout.nFft()))) {}

void OfdmModulator::buildGrid(std::span<const cf64> dataSyms, std::span<cf64> grid) const {
    const auto nFft = static_cast<std::size_t>(layout_.nFft());
    const auto nSymbols = static_cast<std::size_t>(layout_.nSymbols());
    const auto dataCount = static_cast<std::size_t>(layout_.dataRePerFrame());
    if (dataSyms.size() != dataCount || grid.size() != nSymbols * nFft) {
        throw std::invalid_argument(
            "OfdmModulator::buildGrid requires dataRePerFrame() data symbols and nSymbols * nFft grid values");
    }

    std::fill(grid.begin(), grid.end(), cf64{0.0, 0.0});

    const auto& active = layout_.activeBins();
    const auto& dataPos = layout_.dataPositions();
    const auto& pilotPos = layout_.pilotPositions();
    const auto& pilots = layout_.pilotSymbols();
    const auto dataPerSymbol = dataPos.size();

    for (std::size_t m = 0; m < nSymbols; ++m) {
        const std::size_t row = m * nFft;
        for (std::size_t d = 0; d < dataPerSymbol; ++d) {
            const auto bin = static_cast<std::size_t>(
                active[static_cast<std::size_t>(dataPos[d])]);
            grid[row + bin] = dataSyms[m * dataPerSymbol + d];
        }
        for (std::size_t j = 0; j < pilotPos.size(); ++j) {
            const auto bin = static_cast<std::size_t>(
                active[static_cast<std::size_t>(pilotPos[j])]);
            grid[row + bin] = pilots[j];
        }
    }
}

void OfdmModulator::modulate(std::span<const cf64> grid, std::span<cf64> timeSignal) const {
    const auto nFft = static_cast<std::size_t>(layout_.nFft());
    const auto nSymbols = static_cast<std::size_t>(layout_.nSymbols());
    const auto nCp = static_cast<std::size_t>(layout_.cpLen());
    const auto samplesPerSymbol = nFft + nCp;
    if (grid.size() != nSymbols * nFft || timeSignal.size() != nSymbols * samplesPerSymbol) {
        throw std::invalid_argument(
            "OfdmModulator::modulate requires nSymbols * nFft grid values and samplesPerFrame() outputs");
    }

    for (std::size_t m = 0; m < nSymbols; ++m) {
        const std::size_t rowStart = m * nFft;
        const std::size_t outStart = m * samplesPerSymbol;
        engine_->inverse(grid.subspan(rowStart, nFft), timeSignal.subspan(outStart + nCp, nFft));
        for (std::size_t i = 0; i < nCp; ++i) {
            timeSignal[outStart + i] = timeSignal[outStart + nFft + i];
        }
    }
}

}  // namespace ofdm
