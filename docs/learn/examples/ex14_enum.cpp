// Build (from repo root): g++ -std=c++20 -Wall -Wextra -Wconversion -Wsign-conversion -Iinclude -Ibuild/release/_deps/nlohmann_json-src/include docs/learn/examples/ex14_enum.cpp build/release/libofdm_core.a -o /tmp/ex14_enum && /tmp/ex14_enum
#include <iostream>

#include "ofdm/core/types.hpp"

constexpr int orderSquared(ofdm::Modulation m) noexcept {   // noexcept: cannot throw
    const int o = ofdm::order(m);
    return o * o;
}

int main() {
    for (const ofdm::Modulation m : {ofdm::Modulation::QPSK, ofdm::Modulation::QAM16, ofdm::Modulation::QAM64}) {
        std::cout << ofdm::toString(m) << ": order=" << ofdm::order(m)
                  << " bits/sym=" << ofdm::bitsPerSymbol(m)
                  << " index=" << ofdm::modulationIndex(m)
                  << " order^2=" << orderSquared(m) << '\n';
    }
    // A scoped enum does not implicitly convert to int; this is the deliberate cast:
    std::cout << "static_cast<int>(QAM64) = " << static_cast<int>(ofdm::Modulation::QAM64) << '\n';
    return 0;
}
