// Gray-mapped square QAM implementation. Spec: C4, C6, [MAP-1], [MAP-2].
#include "ofdm/phy/qam_modulator.hpp"

#include <cmath>
#include <cstddef>
#include <stdexcept>

#include "ofdm/core/conventions.hpp"

namespace ofdm {

QamModulator::QamModulator(Modulation modulation)
    : modulation_(modulation),
      bitsPerSymbol_(0),
      axisBits_(0),
      axisLevels_(0),
      sqrtEnergy_(0.0),
      levelTable_{} {
    switch (modulation) {
        case Modulation::QPSK:
        case Modulation::QAM16:
        case Modulation::QAM64:
            break;
        default:
            throw std::invalid_argument("QamModulator requires QPSK, 16-QAM or 64-QAM");
    }

    bitsPerSymbol_ = ofdm::bitsPerSymbol(modulation_);
    axisBits_ = bitsPerSymbol_ / 2;
    axisLevels_ = 1 << axisBits_;
    sqrtEnergy_ = std::sqrt(conv::qamEnergy(order(modulation_)));

    // levelTable_[g] is the normalised level for the Gray-coded axis bits g.
    for (int g = 0; g < axisLevels_; ++g) {
        unsigned int index = static_cast<unsigned int>(g);
        if (axisBits_ >= 2) index ^= index >> 1;
        if (axisBits_ >= 3) index ^= index >> 2;
        const double level = (2.0 * static_cast<double>(index) - static_cast<double>(axisLevels_ - 1)) /
                             sqrtEnergy_;
        levelTable_[g] = level;
    }
}

Modulation QamModulator::modulation() const noexcept { return modulation_; }

void QamModulator::map(std::span<const std::uint8_t> bits, std::span<cf64> syms) const {
    const auto k = static_cast<std::size_t>(bitsPerSymbol_);
    if (bits.size() != syms.size() * k) {
        throw std::invalid_argument("QamModulator::map requires bits.size() == syms.size() * bitsPerSymbol()");
    }

    const auto half = static_cast<std::size_t>(axisBits_);
    for (std::size_t s = 0; s < syms.size(); ++s) {
        const std::size_t base = s * k;
        unsigned int reIndex = 0;
        for (std::size_t i = 0; i < half; ++i) {
            reIndex = (reIndex << 1) | (bits[base + i] != 0 ? 1u : 0u);
        }
        unsigned int imIndex = 0;
        for (std::size_t i = 0; i < half; ++i) {
            imIndex = (imIndex << 1) | (bits[base + half + i] != 0 ? 1u : 0u);
        }
        syms[s] = cf64{levelTable_[reIndex], levelTable_[imIndex]};
    }
}

void QamModulator::demapHard(std::span<const cf64> syms, std::span<std::uint8_t> bits) const {
    const auto k = static_cast<std::size_t>(bitsPerSymbol_);
    if (bits.size() != syms.size() * k) {
        throw std::invalid_argument(
            "QamModulator::demapHard requires bits.size() == syms.size() * bitsPerSymbol()");
    }

    const auto half = static_cast<std::size_t>(axisBits_);
    for (std::size_t s = 0; s < syms.size(); ++s) {
        const unsigned int reGray = decideAxis(syms[s].real());
        const unsigned int imGray = decideAxis(syms[s].imag());
        const std::size_t base = s * k;
        for (std::size_t i = 0; i < half; ++i) {
            const unsigned int shift = static_cast<unsigned int>(axisBits_ - 1 - static_cast<int>(i));
            bits[base + i] = static_cast<std::uint8_t>((reGray >> shift) & 1u);
            bits[base + half + i] = static_cast<std::uint8_t>((imGray >> shift) & 1u);
        }
    }
}

unsigned int QamModulator::decideAxis(double x) const noexcept {
    const double v = (sqrtEnergy_ * x + static_cast<double>(axisLevels_ - 1)) / 2.0;
    long index = 0;
    if (!std::isnan(v)) {
        double clipped = v;
        if (clipped < 0.0) clipped = 0.0;
        if (clipped > static_cast<double>(axisLevels_ - 1)) {
            clipped = static_cast<double>(axisLevels_ - 1);
        }
        index = conv::roundHalfAway(clipped);
    }
    const auto i = static_cast<unsigned int>(index);
    return i ^ (i >> 1);
}

}  // namespace ofdm
