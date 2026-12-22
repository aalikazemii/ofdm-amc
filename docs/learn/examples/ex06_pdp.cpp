// Build (from repo root): g++ -std=c++20 -Wall -Wextra -Wconversion -Wsign-conversion -Iinclude -Ibuild/release/_deps/nlohmann_json-src/include docs/learn/examples/ex06_pdp.cpp build/release/libofdm_core.a -o /tmp/ex06_pdp && /tmp/ex06_pdp
#include <cstddef>
#include <iomanip>
#include <iostream>

#include "ofdm/channel/pdp.hpp"

int main() {
    const double fs = 3.84e6;
    const ofdm::PowerDelayProfile epa = ofdm::samplePdp3gpp("EPA", fs);

    std::cout << std::fixed << std::setprecision(16);
    std::cout << "EPA at F_s = " << fs << " Hz\n";
    for (std::size_t l = 0; l < epa.delays.size(); ++l) {
        std::cout << "  d_" << l << " = " << epa.delays[l] << " samples, P_" << l << " = " << epa.powers[l] << '\n';
    }

    const double tFrame = 14.0 * 274.0 / fs;
    std::cout << "T_frame = " << tFrame << " s\n";
    for (const double fd : {5.0, 70.0, 300.0}) {
        std::cout << "rho(" << fd << " Hz) = " << ofdm::rhoFromDoppler(fd, tFrame) << '\n';
    }
    return 0;
}
