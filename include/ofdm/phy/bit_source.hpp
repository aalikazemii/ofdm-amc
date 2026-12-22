// Random bits, packets, padding and error counting. Spec: [PKT-1], [PKT-2], [MET-1], C10.
#pragma once
#include <cstddef>
#include <span>

#include "ofdm/core/config.hpp"
#include "ofdm/core/rng.hpp"
// Exception: sim/metrics.hpp only holds plain counters and includes only core/types.hpp, so there is no include cycle.
#include "ofdm/sim/metrics.hpp"

namespace ofdm {

class BitSource {
public:
    explicit BitSource(const PacketParams& packet);

    std::size_t packetBits() const noexcept;                              // payload + 16
    std::size_t packetsPerFrame(std::size_t frameBits) const noexcept;    // [PKT-1]
    std::size_t paddingBits(std::size_t frameBits) const noexcept;        // [PKT-1]

    /// One call of rng.bits for the whole frame, then attachCrc.
    void fillFrame(Rng& rng, std::span<std::uint8_t> frame) const;
    /// Overwrites the last 16 bits of every packet with its CRC. Payload and padding are not changed.
    void attachCrc(std::span<std::uint8_t> frame) const;
    /// Errors of one frame. Different sizes raise std::invalid_argument.
    FrameResult countErrors(std::span<const std::uint8_t> sent, std::span<const std::uint8_t> received,
                            Modulation modulation) const;

private:
    PacketParams packet_;
};

}  // namespace ofdm
