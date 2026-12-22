// Build (from repo root): g++ -std=c++20 -Wall -Wextra -Wconversion -Wsign-conversion -Ibuild/release/_deps/nlohmann_json-src/include docs/learn/examples/ex10_json.cpp -o /tmp/ex10_json && /tmp/ex10_json
#include <iostream>
#include <string>

#include <nlohmann/json.hpp>

int main() {
    const nlohmann::json j = nlohmann::json::parse(R"({
        "profile": "toy",
        "seed": 7,
        "ofdm": {"n_fft": 64, "n_cp": 16},
        "snr_db": [0.0, 10.0, 2.5]
    })");

    const std::string profile = j.at("profile").get<std::string>();
    const int nFft = j.at("ofdm").at("n_fft").get<int>();
    const double step = j.at("snr_db").at(2).get<double>();

    std::cout << "profile = " << profile << '\n';
    std::cout << "n_fft   = " << nFft << '\n';
    std::cout << "step    = " << step << '\n';
    std::cout << "keys    = ";
    for (auto it = j.begin(); it != j.end(); ++it) std::cout << it.key() << ' ';
    std::cout << '\n' << j.dump(2) << '\n';
    return 0;
}
