// Build (from repo root): g++ -std=c++20 -Wall -Wextra -Wconversion -Wsign-conversion -Iinclude -Ibuild/release/_deps/nlohmann_json-src/include docs/learn/examples/ex11_config_error.cpp build/release/libofdm_core.a -o /tmp/ex11_config_error && /tmp/ex11_config_error
#include <iostream>
#include <string>

#include <nlohmann/json.hpp>

#include "ofdm/core/config.hpp"

int main() {
    nlohmann::json j = nlohmann::json::parse(R"({
        "profile": "bad",
        "ofdm": {"n_fft": 256, "n_active_subcarriers": 200, "n_cp": 18,
                 "n_symbols_per_frame": 14, "pilot_spacing": 8, "subcarrier_spacing_hz": 15000.0},
        "channel": {"type": "tdl", "pdp": "ETU"}
    })");

    try {
        const ofdm::ConfigPtr cfg = ofdm::configFromJson(j);
        std::cout << "accepted: " << cfg->profile << '\n';
    } catch (const ofdm::ConfigError& e) {           // ConfigError derives from std::runtime_error
        std::cout << "rejected: " << e.what() << '\n';
    }

    j["channel"]["allow_isi"] = true;                // the documented escape hatch
    try {
        const ofdm::ConfigPtr cfg = ofdm::configFromJson(j);
        std::cout << "accepted with allow_isi: " << cfg->profile << '\n';
    } catch (const ofdm::ConfigError& e) {
        std::cout << "still rejected: " << e.what() << '\n';
    }
    return 0;
}
