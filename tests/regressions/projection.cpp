#include <array>
#include <utility>
int main() {
    constexpr std::array<std::pair<int, int>, 1> a{{{5, 6}}};
    auto p = &decltype(a)::value_type::first;
    return a.front().*p != 5;
}
