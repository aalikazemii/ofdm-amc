// Build (from repo root): g++ -std=c++20 -Wall -Wextra -Wconversion -Wsign-conversion docs/learn/examples/ex01_complex.cpp -o /tmp/ex01_complex && /tmp/ex01_complex
#include <complex>
#include <iostream>

int main() {
    using cf64 = std::complex<double>;
    const cf64 a{1.0, 1.0};   // 1 + j
    const cf64 b{1.0, -1.0};  // 1 - j

    std::cout << "a        = " << a << '\n';
    std::cout << "a*b      = " << a * b << '\n';      // (1+j)(1-j) = 2 + 0j
    std::cout << "|a|      = " << std::abs(a) << '\n';  // sqrt(2)
    std::cout << "|a|^2    = " << std::norm(a) << '\n'; // 2, no sqrt
    std::cout << "conj(a)  = " << std::conj(a) << '\n';
    std::cout << "exp(j*pi)= " << std::exp(cf64{0.0, 3.14159265358979323846}) << '\n';
    return 0;
}
