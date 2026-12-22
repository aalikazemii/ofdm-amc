// Build (from repo root): g++ -std=c++20 -Wall -Wextra -Wconversion -Wsign-conversion -Iinclude -Ibuild/release/_deps/nlohmann_json-src/include docs/learn/examples/ex04_fft8.cpp build/release/libofdm_core.a -o /tmp/ex04_fft8 && /tmp/ex04_fft8
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iomanip>
#include <iostream>

#include "ofdm/dsp/pocketfft_engine.hpp"

int main() {
    constexpr std::size_t n = 8;
    const auto fft = ofdm::makeFftEngine(n);   // std::unique_ptr<ofdm::IFftEngine>

    ofdm::CVec x(n, ofdm::cf64{0.0, 0.0});
    x[0] = ofdm::cf64{1.0, 0.0};               // delta at n = 0

    ofdm::CVec X(n);
    fft->forward(x, X);                        // X[k] = 1/sqrt(N) for every k

    std::cout << std::fixed << std::setprecision(6);
    for (std::size_t k = 0; k < n; ++k) std::cout << "X[" << k << "] = " << X[k] << '\n';

    ofdm::CVec y(n);
    fft->inverse(X, y);                        // back to the delta
    double err = 0.0;
    for (std::size_t i = 0; i < n; ++i) err = std::max(err, std::abs(y[i] - x[i]));
    std::cout << "1/sqrt(8) = " << 1.0 / std::sqrt(8.0) << '\n';
    std::cout << "round-trip max error = " << err << '\n';
    return 0;
}
