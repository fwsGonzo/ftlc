#include <span>
#include <type_traits>
#include <vector>

using Size = std::size_t;
using View = std::span<const int* const>;
static_assert(std::is_constructible_v<View, int**, Size>);
static_assert(std::is_convertible_v<const std::vector<int*>&, View>);
static_assert(std::is_convertible_v<std::span<int* const>, View>);
static_assert(!std::is_constructible_v<std::span<const int*>, int**, Size>);
static_assert(!std::is_constructible_v<std::span<int>, const int*, Size>);
static_assert(!std::is_constructible_v<std::span<int>, volatile int*, Size>);
int main() {}
