// CRC-16/CCITT-FALSE. Spec: C6, C7, [CRC-1].
#pragma once
#include <cstdint>
#include <span>

namespace ofdm {

class Crc16 {
public:
    /// CRC of a bit string, one bit per byte, first transmitted bit first.
    static std::uint16_t compute(std::span<const std::uint8_t> bits) noexcept;
    /// Writes the 16 CRC bits, most significant first. out.size() must be 16, else std::invalid_argument.
    static void write(std::uint16_t crc, std::span<std::uint8_t> out);
    /// True if payload and CRC together give 0.
    static bool check(std::span<const std::uint8_t> packet) noexcept;
};

}  // namespace ofdm
