// Gray-mapped square QAM. Spec: [MAP-1], [MAP-2]. Implementation: Phase 2 (WBS 2.2).
#pragma once
#include <cstdint>
#include <span>

#include "ofdm/core/types.hpp"

namespace ofdm {

class IModulator {
public:
    virtual ~IModulator() = default;
    virtual Modulation modulation() const noexcept = 0;
    int bitsPerSymbol() const noexcept { return ofdm::bitsPerSymbol(modulation()); }
    /// bits.size() == syms.size() * bitsPerSymbol(); unit average energy.
    virtual void map(std::span<const std::uint8_t> bits, std::span<cf64> syms) const = 0;
    /// Minimum-distance hard decision by independent I/Q slicing.
    virtual void demapHard(std::span<const cf64> syms, std::span<std::uint8_t> bits) const = 0;
};

}  // namespace ofdm
