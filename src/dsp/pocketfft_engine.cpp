// PocketFFT back end with unitary scaling. Spec: C2, [DFT-1], DP1.
#include <cmath>
#include <stdexcept>
#include <string>

#include "ofdm/dsp/pocketfft_engine.hpp"
#include "pocketfft_hdronly.h"

namespace ofdm {
namespace {

class PocketFftEngine final : public IFftEngine {
public:
    explicit PocketFftEngine(std::size_t n)
        : n_(n), shape_{n}, stride_{static_cast<std::ptrdiff_t>(sizeof(cf64))}, axes_{0},
          scale_(1.0 / std::sqrt(static_cast<double>(n))) {}

    std::size_t size() const noexcept override { return n_; }
    void forward(std::span<const cf64> in, std::span<cf64> out) const override { run(in, out, true); }
    void inverse(std::span<const cf64> in, std::span<cf64> out) const override { run(in, out, false); }

private:
    void run(std::span<const cf64> in, std::span<cf64> out, bool fwd) const {
        if (in.size() != n_ || out.size() != n_) throw std::invalid_argument("FFT size mismatch");
        // Strides are in BYTES. fct = 1/sqrt(N) in BOTH directions (unitary, C2).
        // PocketFFT caches plans internally, so repeated calls do not re-plan.
        pocketfft::c2c(shape_, stride_, stride_, axes_, fwd, in.data(), out.data(), scale_);
    }

    std::size_t n_;
    pocketfft::shape_t shape_;
    pocketfft::stride_t stride_;
    pocketfft::shape_t axes_;
    double scale_;
};

}  // namespace

std::unique_ptr<IFftEngine> makeFftEngine(std::size_t n, std::string_view backend) {
    if (n < 2) throw ConfigError("[DP1] FFT size must be >= 2");
    if (backend == "pocketfft") return std::make_unique<PocketFftEngine>(n);
    throw ConfigError("[DP1] unknown FFT back end '" + std::string(backend) + "'");
}

}  // namespace ofdm
