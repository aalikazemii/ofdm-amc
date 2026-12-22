// CRC-16/CCITT-FALSE implementation. Spec: C6, C7, [CRC-1].
#include "ofdm/phy/crc16.hpp"

#include <cstddef>
#include <stdexcept>

#include "ofdm/core/conventions.hpp"

namespace ofdm {

std::uint16_t Crc16::compute(std::span<const std::uint8_t> bits) noexcept {
    std::uint16_t reg = static_cast<std::uint16_t>(conv::kCrcInit);
    for (const std::uint8_t bit : bits) {
        const std::uint16_t top = static_cast<std::uint16_t>((reg >> (conv::kCrcBits - 1)) & 1u);
        reg = static_cast<std::uint16_t>(reg << 1);
        if ((static_cast<std::uint16_t>(bit & 1u) ^ top) != 0u) {
            reg = static_cast<std::uint16_t>(reg ^ static_cast<std::uint16_t>(conv::kCrcPoly));
        }
    }
    return reg;
}

void Crc16::write(std::uint16_t crc, std::span<std::uint8_t> out) {
    if (out.size() != static_cast<std::size_t>(conv::kCrcBits)) {
        throw std::invalid_argument("Crc16::write requires exactly 16 output bits");
    }
    for (int i = 0; i < conv::kCrcBits; ++i) {
        const int shift = conv::kCrcBits - 1 - i;
        out[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>((static_cast<unsigned>(crc) >> shift) & 1u);
    }
}

bool Crc16::check(std::span<const std::uint8_t> packet) noexcept { return compute(packet) == 0u; }

}  // namespace ofdm
