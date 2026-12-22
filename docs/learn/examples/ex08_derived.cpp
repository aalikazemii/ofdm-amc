// Build (from repo root): g++ -std=c++20 -Wall -Wextra -Wconversion -Wsign-conversion -Iinclude -Ibuild/release/_deps/nlohmann_json-src/include docs/learn/examples/ex08_derived.cpp build/release/libofdm_core.a -o /tmp/ex08_derived && /tmp/ex08_derived
#include <iomanip>
#include <iostream>

#include "ofdm/core/config.hpp"

int main() {
    const ofdm::SimConfig cfg;                 // all default member initialisers
    const ofdm::Derived d = ofdm::derive(cfg);

    std::cout << std::fixed << std::setprecision(4);
    std::cout << "F_s = " << d.fsHz / 1e6 << " MHz, T_frame = " << d.tFrameS * 1e3 << " ms\n";
    std::cout << "pilots/data/null = " << d.nPilot << '/' << d.nData << '/' << d.nNull << '\n';
    std::cout << "eta = " << d.efficiency << ", rho = " << d.rho << '\n';

    std::cout << std::left << std::setw(8) << "mod" << std::right << std::setw(8) << "bits" << std::setw(8)
              << "pkts" << std::setw(8) << "pad" << std::setw(14) << "Mb/s" << std::setw(8) << "SE" << '\n';
    for (const auto& pm : d.perMod) {
        std::cout << std::left << std::setw(8) << ofdm::toString(pm.m) << std::right << std::setw(8)
                  << pm.bitsPerFrame << std::setw(8) << pm.packetsPerFrame << std::setw(8) << pm.paddingBits
                  << std::setw(14) << pm.peakGoodputBps / 1e6 << std::setw(8) << pm.peakSe << '\n';
    }
    return 0;
}
