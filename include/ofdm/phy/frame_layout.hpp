// Resource-grid layout and pilots. Spec: [GRID-1..3], [PN-1..2].
#pragma once
#include <vector>

#include "ofdm/core/config.hpp"
#include "ofdm/core/types.hpp"

namespace ofdm {

class FrameLayout {
public:
    explicit FrameLayout(const OfdmParams& p);

    int nFft() const noexcept { return nFft_; }
    int nActive() const noexcept { return static_cast<int>(activeBins_.size()); }
    int nSymbols() const noexcept { return nSym_; }
    int cpLen() const noexcept { return nCp_; }

    const std::vector<int>& logicalIndex() const noexcept { return logical_; }     // l_a
    const std::vector<int>& activeBins() const noexcept { return activeBins_; }    // b_a
    const std::vector<int>& pilotPositions() const noexcept { return pilotPos_; }  // P
    const std::vector<int>& dataPositions() const noexcept { return dataPos_; }    // D
    const std::vector<int>& nullBins() const noexcept { return nullBins_; }
    const CVec& pilotSymbols() const noexcept { return pilots_; }                  // c_j

    int dataRePerSymbol() const noexcept { return static_cast<int>(dataPos_.size()); }
    int dataRePerFrame() const noexcept { return nSym_ * dataRePerSymbol(); }
    int samplesPerSymbol() const noexcept { return nFft_ + nCp_; }
    int samplesPerFrame() const noexcept { return nSym_ * samplesPerSymbol(); }

private:
    int nFft_, nSym_, nCp_;
    std::vector<int> logical_, activeBins_, pilotPos_, dataPos_, nullBins_;
    CVec pilots_;
};

Bits pn9(int nBits);               // [PN-1]
CVec pilotSequence(int nPilots);   // [PN-2]

}  // namespace ofdm
