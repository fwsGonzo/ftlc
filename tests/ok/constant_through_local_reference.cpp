// A constant expression can read a constant object through a local reference that is not constexpr itself.
#include <array>
#include <cstdio>
#include <string_view>

struct Text {
    std::string_view s;
    template <class T> consteval Text(const T& t) : s(t) {}
};
struct Item {
    int k;
    const char* text;
};
constexpr Item items[] = {{1, "one"}, {2, "three"}};
constexpr std::array<Item, 2> more{{{3, "a"}, {4, "bcde"}}};

int size(Text t) { return int(t.s.size()); }

template <int K> int sizes() {
    const Item& a = items[K];
    const Item& b = more[K];
    static_assert(a.k == K + 1 && b.k == K + 3);
    return 10 * size(a.text) + size(b.text);
}

int at(int i) {
    const Item& a = items[i];
    return a.k;
}

int main() {
    std::printf("%d %d %d %d\n", sizes<0>(), sizes<1>(), at(0), at(1));
    return !(sizes<0>() == 31 && sizes<1>() == 54 && at(0) == 1 && at(1) == 2);
}
