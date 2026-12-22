// Build (from repo root): g++ -std=c++20 -Wall -Wextra -Wconversion -Wsign-conversion docs/learn/examples/ex18_map.cpp -o /tmp/ex18_map && /tmp/ex18_map
#include <cmath>
#include <iostream>
#include <map>

int main() {
    const double fs = 3.84e6;
    const double delaysNs[] = {0.0, 30.0, 190.0, 410.0};
    const double powersDb[] = {0.0, -1.0, -17.2, -20.8};

    std::map<int, double> merged;   // sorted by delay, unique keys
    for (int i = 0; i < 4; ++i) {
        const int d = static_cast<int>(std::lround(delaysNs[i] * 1e-9 * fs));
        merged[d] += std::pow(10.0, powersDb[i] / 10.0);   // co-located taps add up
    }
    double total = 0.0;
    for (const auto& [delay, power] : merged) {
        (void)delay;
        total += power;
    }
    for (const auto& [delay, power] : merged) {
        std::cout << "d=" << delay << " P=" << power / total << '\n';
    }
    return 0;
}
