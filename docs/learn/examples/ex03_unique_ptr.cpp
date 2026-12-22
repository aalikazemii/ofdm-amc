// Build (from repo root): g++ -std=c++20 -Wall -Wextra -Wconversion -Wsign-conversion docs/learn/examples/ex03_unique_ptr.cpp -o /tmp/ex03_unique_ptr && /tmp/ex03_unique_ptr
#include <iostream>
#include <memory>
#include <string>
#include <vector>

// An abstract interface: no object of this type can ever be created.
class Shape {
public:
    virtual ~Shape() = default;                 // required: delete through Shape*
    virtual double area() const = 0;            // pure virtual: subclasses must implement
    virtual std::string name() const = 0;
};

class Square final : public Shape {             // final: nobody may derive from Square
public:
    explicit Square(double side) : side_(side) {}
    double area() const override { return side_ * side_; }
    std::string name() const override { return "square"; }

private:
    double side_;
};

class Circle final : public Shape {
public:
    explicit Circle(double r) : r_(r) {}
    double area() const override { return 3.141592653589793 * r_ * r_; }
    std::string name() const override { return "circle"; }

private:
    double r_;
};

int main() {
    // unique_ptr owns exactly one object; it cannot be copied, only moved.
    std::vector<std::unique_ptr<Shape>> shapes;
    shapes.push_back(std::make_unique<Square>(2.0));
    shapes.push_back(std::make_unique<Circle>(1.0));

    double total = 0.0;
    for (const auto& s : shapes) {
        std::cout << s->name() << " area = " << s->area() << '\n';
        total += s->area();
    }
    std::cout << "total = " << total << '\n';
    return 0;   // unique_ptr deletes both objects here (RAII)
}
