// Resource-grid layout and PN9 pilots. Spec: [GRID-1..3], [PN-1..2].
#include "ofdm/phy/frame_layout.hpp"

#include <cmath>
#include <cstddef>
#include <vector>

namespace ofdm {

FrameLayout::FrameLayout(const OfdmParams& p)
    : nFft_(p.nFft), nSym_(p.nSymbolsPerFrame), nCp_(p.nCp) {
    const int k = p.nActiveSubcarriers;
    const int half = k / 2;

    logical_.reserve(static_cast<std::size_t>(k));
    activeBins_.reserve(static_cast<std::size_t>(k));
    for (int l = -half; l <= half; ++l) {
        if (l == 0) continue;   // DC is never active [GRID-1]
        logical_.push_back(l);
        activeBins_.push_back(((l % nFft_) + nFft_) % nFft_);
    }

    // [GRID-2] comb pilots in every symbol, data on the remaining positions.
    const int dF = p.pilotSpacing;
    for (int a = 0; a < k; a += dF) pilotPos_.push_back(a);
    for (int a = 0; a < k; ++a) {
        if (a % dF != 0) dataPos_.push_back(a);
    }

    // [GRID-2] null bins: every FFT bin that is not active, in ascending order (includes DC).
    std::vector<bool> active(static_cast<std::size_t>(nFft_), false);
    for (const int b : activeBins_) active[static_cast<std::size_t>(b)] = true;
    for (int b = 0; b < nFft_; ++b) {
        if (!active[static_cast<std::size_t>(b)]) nullBins_.push_back(b);
    }

    pilots_ = pilotSequence(static_cast<int>(pilotPos_.size()));
}

Bits pn9(int nBits) {
    // [PN-1] s[i+9] = s[i+5] XOR s[i], s[0..8] = 1, output pn[n] = s[n+9].
    std::vector<int> s(9, 1);
    while (static_cast<int>(s.size()) < nBits + 9) {
        const std::size_t i = s.size() - 9;
        s.push_back(s[i + 5] ^ s[i]);
    }
    Bits out;
    out.reserve(static_cast<std::size_t>(nBits));
    for (int n = 0; n < nBits; ++n) {
        out.push_back(static_cast<std::uint8_t>(s[static_cast<std::size_t>(n) + 9]));
    }
    return out;
}

CVec pilotSequence(int nPilots) {
    // [PN-2] c_j = ((1 - 2 pn[2j]) + j (1 - 2 pn[2j+1])) / sqrt(2), unit energy.
    const Bits c = pn9(2 * nPilots);
    CVec out;
    out.reserve(static_cast<std::size_t>(nPilots));
    const double scale = std::sqrt(2.0);
    for (int j = 0; j < nPilots; ++j) {
        const auto idx = static_cast<std::size_t>(j);
        const double re = 1.0 - 2.0 * static_cast<double>(c[2 * idx]);
        const double im = 1.0 - 2.0 * static_cast<double>(c[2 * idx + 1]);
        out.emplace_back(re / scale, im / scale);
    }
    return out;
}

}  // namespace ofdm
