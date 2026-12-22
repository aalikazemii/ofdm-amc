// Build (from repo root): g++ -std=c++20 -Wall -Wextra -Wconversion -Wsign-conversion docs/learn/examples/ex13_string_view.cpp -o /tmp/ex13_string_view && /tmp/ex13_string_view
#include <iostream>
#include <string>
#include <string_view>

// string_view is a non-owning (pointer, length) pair: no allocation, no copy.
bool isPocketFft(std::string_view backend) { return backend == "pocketfft"; }

int main() {
    const std::string owned = "pocketfft";
    std::cout << "from std::string   : " << isPocketFft(owned) << '\n';
    std::cout << "from string literal: " << isPocketFft("pocketfft") << '\n';
    std::cout << "from substring     : " << isPocketFft(std::string_view{"pocketfft-v2"}.substr(0, 9)) << '\n';

    // Danger: a view must never outlive the characters it points at.
    const std::string_view view = owned;
    std::cout << "view size = " << view.size() << ", first = " << view.front() << '\n';
    return 0;
}
