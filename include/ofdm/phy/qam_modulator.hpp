// Gray-mapped square QAM. Spec: C4, C6, [MAP-1], [MAP-2].
#pragma once
#include <cstdint>
#include <span>

#include "ofdm/phy/imodulator.hpp"

namespace ofdm {

class QamModulator final : public IModulator {
public:
    /// Raises std::invalid_argument if the value is not QPSK, 16-QAM or 64-QAM.
    explicit QamModulator(Modulation modulation);

    Modulation modulation() const noexcept override;
    /// bits.size() must be syms.size() * bitsPerSymbol(), else std::invalid_argument.
    void map(std::span<const std::uint8_t> bits, std::span<cf64> syms) const override;
    /// The same rule for the sizes. No memory allocation.
    void demapHard(std::span<const cf64> syms, std::span<std::uint8_t> bits) const override;

private:
    unsigned int decideAxis(double x) const noexcept;

    Modulation modulation_;
    int bitsPerSymbol_;
    int axisBits_;
    int axisLevels_;
    double sqrtEnergy_;
    double levelTable_[8]{};
};

}  // namespace ofdm
