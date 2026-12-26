template <int N, int M = 0> struct Item {};
template <int N> using Short = Item<N>;
template <class T> struct Pick;
template <int N, int M> struct Pick<Item<N, M>> {
    static constexpr int value = 1;
};
template <int N> struct Pick<Short<N>> {
    static constexpr int value = 2;
};
int main() { return Pick<Item<3>>::value != 2 || Pick<Item<3, 1>>::value != 1; }
