// Build (from repo root): g++ -std=c++20 -Wall -Wextra -Wconversion -Wsign-conversion -Iinclude -Ibuild/release/_deps/nlohmann_json-src/include docs/learn/examples/ex16_load_config.cpp build/release/libofdm_core.a -o /tmp/ex16_load_config && /tmp/ex16_load_config
#include <filesystem>
#include <iostream>

#include "ofdm/core/config.hpp"

int main() {
    const std::filesystem::path file = "configs/default.json";
    try {
        const ofdm::ConfigPtr cfg = ofdm::loadConfig(file);   // shared_ptr<const SimConfig>
        std::cout << "loaded profile = " << cfg->profile << '\n';
        std::cout << "seed = " << cfg->seed << '\n';
        std::cout << "N = " << cfg->ofdm.nFft << ", K = " << cfg->ofdm.nActiveSubcarriers
                  << ", CP = " << cfg->ofdm.nCp << '\n';
        // cfg->ofdm.nFft = 512;   // would not compile: cfg points to const SimConfig
    } catch (const ofdm::ConfigError& e) {
        std::cerr << "configuration error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
