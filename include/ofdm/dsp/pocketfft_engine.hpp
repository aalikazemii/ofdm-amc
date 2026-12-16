// Factory for the FFT back end (DP1: "pocketfft").
#pragma once
#include <cstddef>
#include <memory>
#include <string_view>

#include "ofdm/dsp/ifft_engine.hpp"

namespace ofdm {

/// Throws ConfigError if n < 2 or the back end is unknown.
std::unique_ptr<IFftEngine> makeFftEngine(std::size_t n, std::string_view backend = "pocketfft");

}  // namespace ofdm
