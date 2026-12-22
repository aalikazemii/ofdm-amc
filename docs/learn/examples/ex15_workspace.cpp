// Build (from repo root): g++ -std=c++20 -Wall -Wextra -Wconversion -Wsign-conversion -Iinclude -Ibuild/release/_deps/nlohmann_json-src/include docs/learn/examples/ex15_workspace.cpp build/release/libofdm_core.a -o /tmp/ex15_workspace && /tmp/ex15_workspace
#include <cstddef>
#include <iostream>
#include <utility>

#include "ofdm/core/workspace.hpp"

int main() {
    const ofdm::FrameLayout layout{ofdm::OfdmParams{}};
    ofdm::Workspace ws{layout};                  // all buffers allocated once, here

    const std::size_t before = ws.txGrid().size();
    const ofdm::cf64* ptrBefore = ws.txGrid().data();

    std::cout << "txGrid elements   = " << before << '\n';
    std::cout << "txBits elements   = " << ws.txBits().size() << '\n';
    std::cout << "fftScratch elements = " << ws.fftScratch().size() << '\n';

    ofdm::Workspace moved = std::move(ws);       // move, not copy: the buffers keep their addresses
    std::cout << "after move size   = " << moved.txGrid().size() << ", pointer kept = "
              << (moved.txGrid().data() == ptrBefore ? "yes" : "no") << '\n';
    return 0;
}
