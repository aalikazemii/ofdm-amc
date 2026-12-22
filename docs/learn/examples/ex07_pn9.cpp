// Build (from repo root): g++ -std=c++20 -Wall -Wextra -Wconversion -Wsign-conversion -Iinclude -Ibuild/release/_deps/nlohmann_json-src/include docs/learn/examples/ex07_pn9.cpp build/release/libofdm_core.a -o /tmp/ex07_pn9 && /tmp/ex07_pn9
#include <cstddef>
#include <iostream>
#include <string>

#include "ofdm/phy/frame_layout.hpp"

int main() {
    const ofdm::Bits bits = ofdm::pn9(64);
    std::string s;
    for (const std::uint8_t b : bits) s.push_back(b != 0 ? '1' : '0');
    std::cout << "pn9(64) = " << s << '\n';

    const ofdm::Bits period = ofdm::pn9(511);
    std::size_t ones = 0;
    for (const std::uint8_t b : period) ones += b;
    std::cout << "period length = " << period.size() << ", ones = " << ones << '\n';

    const ofdm::CVec pilots = ofdm::pilotSequence(8);
    std::cout << "first 8 pilots (re, im):\n";
    for (const auto& c : pilots) std::cout << "  (" << c.real() << ", " << c.imag() << ")\n";
    return 0;
}
