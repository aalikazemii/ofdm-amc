// Build (from repo root): g++ -std=c++20 -Wall -Wextra -Wconversion -Wsign-conversion -Ibuild/release/_deps/cli11-src/include docs/learn/examples/ex17_cli11.cpp -o /tmp/ex17_cli11 && /tmp/ex17_cli11 --config a.json --describe
#include <iostream>
#include <string>

#include <CLI/CLI.hpp>

int main(int argc, char** argv) {
    CLI::App app{"toy CLI"};
    std::string config;
    bool describe = false;
    app.add_option("--config", config, "config file")->required();
    app.add_flag("--describe", describe, "print derived values");

    try {
        app.parse(argc, argv);
    } catch (const CLI::ParseError& e) {
        std::cerr << "usage error: " << e.what() << '\n';
        return 2;
    }
    std::cout << "config=" << config << " describe=" << (describe ? "yes" : "no") << '\n';
    return 0;
}
