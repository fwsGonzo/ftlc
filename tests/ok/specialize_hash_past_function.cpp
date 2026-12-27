// A function named hash, global or brought in by a using-directive, does not hide std::hash from its specializations.
#include <functional>
inline unsigned hash(unsigned x) { return x * 3; }
namespace app {
namespace look { inline unsigned hash(int x) { return unsigned(x) * 5; } }
using namespace look;
template <class T> struct Ptr { T* p; };
struct Key { int x; };
struct Other { int x; };
}
using namespace app;
namespace std {
template <class T> struct hash<app::Ptr<T>> {
    size_t operator()(const app::Ptr<T>& s) const noexcept { return size_t(*s.p); }
};
template <> struct hash<app::Other> {
    size_t operator()(const app::Other& s) const noexcept { return size_t(s.x) + 1; }
};
}
template <> struct std::hash<app::Key> {
    std::size_t operator()(const app::Key& s) const noexcept { return std::size_t(s.x); }
};
int main() {
    int v = 9;
    return !(std::hash<app::Ptr<int>>{}({&v}) == 9 && std::hash<app::Key>{}({4}) == 4 && std::hash<app::Other>{}({4}) == 5
             && ::hash(2u) == 6);
}
