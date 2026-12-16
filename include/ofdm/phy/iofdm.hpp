// OFDM modulator / demodulator. Spec: [GRID-3], [OFDM-1..3]. Implementation: Phase 2 (WBS 2.3-2.4).
#pragma once
#include <span>

#include "ofdm/core/types.hpp"

namespace ofdm {

class IOfdmModulator {
public:
    virtual ~IOfdmModulator() = default;
    /// Data symbols (data-RE order) + pilots -> grid [nSym][nFft]; zeros on null bins.
    virtual void buildGrid(std::span<const cf64> dataSyms, std::span<cf64> grid) const = 0;
    /// Unitary IFFT per symbol, prepend CP, serialise -> nSym * (nFft + nCp) samples.
    virtual void modulate(std::span<const cf64> grid, std::span<cf64> timeSignal) const = 0;
};

class IOfdmDemodulator {
public:
    virtual ~IOfdmDemodulator() = default;
    /// Drop the first nCp samples of each symbol, unitary FFT per symbol -> grid [nSym][nFft].
    virtual void demodulate(std::span<const cf64> timeSignal, std::span<cf64> grid) const = 0;
};

}  // namespace ofdm
