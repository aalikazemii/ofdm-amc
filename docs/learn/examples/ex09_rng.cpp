// Build (from repo root): g++ -std=c++20 -Wall -Wextra -Wconversion -Wsign-conversion -Iinclude -Ibuild/release/_deps/nlohmann_json-src/include docs/learn/examples/ex09_rng.cpp build/release/libofdm_core.a -o /tmp/ex09_rng && /tmp/ex09_rng
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <vector>

#include "ofdm/core/rng.hpp"

int main() {
    ofdm::Bits a(32, 0);
    ofdm::Rng rngA(42, 3);            // (baseSeed, streamId)
    rngA.bits(a);

    ofdm::Bits b(32, 0);
    ofdm::Rng rngB(42, 4);            // same seed, different stream
    rngB.bits(b);

    std::size_t same = 0;
    for (std::size_t i = 0; i < a.size(); ++i) if (a[i] == b[i]) ++same;

    std::cout << "stream 3: ";
    for (const auto bit : a) std::cout << static_cast<int>(bit);
    std::cout << "\nstream 4: ";
    for (const auto bit : b) std::cout << static_cast<int>(bit);
    std::cout << "\npositions equal = " << same << " / " << a.size() << '\n';
    return 0;
}
