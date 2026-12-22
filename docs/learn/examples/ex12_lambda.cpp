// Build (from repo root): g++ -std=c++20 -Wall -Wextra -Wconversion -Wsign-conversion docs/learn/examples/ex12_lambda.cpp -o /tmp/ex12_lambda && /tmp/ex12_lambda
#include <algorithm>
#include <cstddef>
#include <iostream>
#include <string>
#include <vector>

int main() {
    std::vector<std::string> names{"EVA", "EPA", "ETU", "EXP"};

    // A lambda is an unnamed function object; [&] captures by reference.
    std::sort(names.begin(), names.end(), [](const std::string& a, const std::string& b) { return a < b; });

    std::cout << "sorted:";
    for (const auto& n : names) std::cout << ' ' << n;
    std::cout << '\n';

    std::size_t count = 0;
    // Range-for with a capturing lambda: count names that start with 'E'.
    std::for_each(names.begin(), names.end(), [&count](const std::string& n) {
        if (!n.empty() && n.front() == 'E') ++count;
    });
    std::cout << "names starting with E = " << count << '\n';
    return 0;
}
