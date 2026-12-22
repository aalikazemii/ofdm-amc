// Build (from repo root): g++ -std=c++20 -Wall -Wextra -Wconversion -Wsign-conversion -Iinclude -Ibuild/release/_deps/nlohmann_json-src/include docs/learn/examples/ex05_bins.cpp build/release/libofdm_core.a -o /tmp/ex05_bins && /tmp/ex05_bins
#include <cstddef>
#include <iostream>

#include "ofdm/phy/frame_layout.hpp"

int main() {
    const ofdm::FrameLayout layout{ofdm::OfdmParams{}};   // default profile: N=256, K=200, CP=18, Df=8

    std::cout << "N=" << layout.nFft() << " K=" << layout.nActive() << " CP=" << layout.cpLen() << '\n';
    std::cout << "pilots=" << layout.pilotPositions().size() << " data=" << layout.dataPositions().size()
              << " null=" << layout.nullBins().size() << '\n';

    std::cout << "first 5 logical l :";
    for (std::size_t i = 0; i < 5; ++i) std::cout << ' ' << layout.logicalIndex()[i];
    std::cout << "\nlast  5 logical l :";
    for (std::size_t i = layout.logicalIndex().size() - 5; i < layout.logicalIndex().size(); ++i)
        std::cout << ' ' << layout.logicalIndex()[i];

    std::cout << "\nfirst 5 FFT bins  :";
    for (std::size_t i = 0; i < 5; ++i) std::cout << ' ' << layout.activeBins()[i];
    std::cout << "\nlast  5 FFT bins  :";
    for (std::size_t i = layout.activeBins().size() - 5; i < layout.activeBins().size(); ++i)
        std::cout << ' ' << layout.activeBins()[i];

    std::cout << "\nfirst 5 pilots    :";
    for (std::size_t i = 0; i < 5; ++i) std::cout << ' ' << layout.pilotPositions()[i];
    std::cout << "\nfirst 5 null bins :";
    for (std::size_t i = 0; i < 5; ++i) std::cout << ' ' << layout.nullBins()[i];
    std::cout << '\n';
    return 0;
}
