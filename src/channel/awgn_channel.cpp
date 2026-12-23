// AWGN channel implementation. Spec: [CH-4], [CH-5], C3.
#include "ofdm/channel/awgn_channel.hpp"

#include <algorithm>
#include <cstddef>
#include <stdexcept>

namespace ofdm {

void AwgnChannel::advanceFrame(Rng& rng) { (void)rng; }

void AwgnChannel::apply(std::span<const cf64> x, std::span<cf64> y) const {
    if (x.size() != y.size()) {
        throw std::invalid_argument("AwgnChannel::apply requires input and output of equal size");
    }
    std::copy(x.begin(), x.end(), y.begin());
}

void AwgnChannel::frequencyResponse(std::span<cf64> H) const {
    std::fill(H.begin(), H.end(), cf64{1.0, 0.0});
}

int AwgnChannel::maxDelay() const noexcept { return 0; }

}  // namespace ofdm
