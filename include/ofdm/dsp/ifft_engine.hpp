// Unitary DFT behind an interface. Spec: C2, [DFT-1]. DP1 selects PocketFFT.
#pragma once
#include <cstddef>
#include <span>

#include "ofdm/core/types.hpp"

namespace ofdm {

/// forward: X[k] = N^{-1/2} sum_n x[n] e^{-j 2 pi k n / N}
/// inverse: x[n] = N^{-1/2} sum_k X[k] e^{+j 2 pi k n / N}
/// in.size() == out.size() == size(), else std::invalid_argument. In-place calls are allowed.
class IFftEngine {
public:
    virtual ~IFftEngine() = default;
    virtual std::size_t size() const noexcept = 0;
    virtual void forward(std::span<const cf64> in, std::span<cf64> out) const = 0;
    virtual void inverse(std::span<const cf64> in, std::span<cf64> out) const = 0;
};

}  // namespace ofdm
