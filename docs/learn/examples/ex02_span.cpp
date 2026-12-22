// Build (from repo root): g++ -std=c++20 -Wall -Wextra -Wconversion -Wsign-conversion docs/learn/examples/ex02_span.cpp -o /tmp/ex02_span && /tmp/ex02_span
#include <array>
#include <cstddef>
#include <iostream>
#include <span>
#include <vector>

// A view: no copy, no ownership, and the size travels with the pointer.
double sum(std::span<const double> v) {
    double acc = 0.0;
    for (const double x : v) acc += x;
    return acc;
}

void fill(std::span<double> v) {
    for (std::size_t i = 0; i < v.size(); ++i) v[i] = static_cast<double>(i);
}

int main() {
    std::vector<double> vec{1.0, 2.0, 3.0};
    std::array<double, 2> arr{10.0, 20.0};

    std::cout << "sum(vector) = " << sum(vec) << '\n';
    std::cout << "sum(array)  = " << sum(arr) << '\n';

    fill(vec);
    std::cout << "vec[0..2]   = " << vec[0] << ' ' << vec[1] << ' ' << vec[2] << '\n';
    std::cout << "span size   = " << std::span<const double>(vec).size() << '\n';
    return 0;
}
