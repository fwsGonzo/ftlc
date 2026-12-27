// Each fold copies its pattern once per element, and copies with bodies stay: more than half a million tokens in all.
#include <utility>
template <int N, class... A> int each(A... a) {
    int r = 0;
    ([&] { if (a > N) { r += int(a) - N; } else { r -= N - int(a); } r += (int(a) * 2 + 1) - (int(a) + int(a)); }(), ...);
    return r;
}
template <int N, int... I> int row(std::integer_sequence<int, I...>) { return each<N>(I...); }
template <int... N> int all(std::integer_sequence<int, N...>) { return (row<N>(std::make_integer_sequence<int, 64>{}) + ...); }
int main() {
    int want = 0;
    for (int n = 0; n < 200; ++n) for (int i = 0; i < 64; ++i) want += i - n + 1;
    return all(std::make_integer_sequence<int, 200>{}) != want;
}
