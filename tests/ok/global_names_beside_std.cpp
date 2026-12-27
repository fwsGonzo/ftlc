// In the program's own namespace std, a name means std's before the global one, also in a body that is read later.
#include <functional>
#include <string>
#include <unordered_map>
#include <utility>
inline unsigned hash(unsigned x) { return x ^ 61; }
inline int less(int x) { return x; }
struct string { int z = 9; };
struct Key {
    int k = 0;
    std::string s;
    bool operator==(const Key& o) const { return k == o.k && s == o.s; }
};
int limit() { return 30; }
namespace std {
template <> struct hash<Key> {
    size_t operator()(const Key& m) const {
        switch (m.k) {
        case 0: return hash<string>()(m.s);
        case 1: { auto value = m.k; return hash<decltype(value)>()(value); }
        }
        return hash<bool>()(m.k > limit());
    }
};
template <> struct less<Key> {
    bool operator()(const Key& a, const Key& b) const { string t = a.s; return less<string>()(t, b.s); }
};
template <class T> struct greater<pair<Key, T>> {
    bool operator()(const Key& a, const Key& b) const { string t = a.s; return greater<string>()(t, b.s); }
};
}
unsigned later() { return hash(1); }
int main() {
    std::unordered_map<Key, int> m;
    m[{1, ""}] = 4, m[{0, "x"}] = 5, m[{7, "y"}] = 6;
    Key a{1, "a"}, b{2, "b"};
    string g;
    return !(m[{1, ""}] == 4 && m[{0, "x"}] == 5 && m[{7, "y"}] == 6 && hash(1) == 60 && later() == 60 && less(3) == 3 && g.z == 9
             && std::less<Key>()(a, b) && !std::greater<std::pair<Key, int>>()(a, b) && std::hash<Key>()({0, "q"}) == std::hash<std::string>()("q"));
}
