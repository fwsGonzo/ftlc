// CHECK expands differently in the files, in the bodies of Arena's functions: it is one class, that Machine and the
// files' own functions name alike.
#pragma once
#include <memory>
namespace r {
struct Arena {
    explicit Arena(int n) : a(n), b{n} { if (CHECK(n < 0)) a = 0; }
    Arena(const Arena& o) : a(o.a) { if (CHECK(o.a < 0)) a = 0; }
    int get() const { if (CHECK(a > 100)) return -1; return a; }
    auto next() const& -> int { return CHECK(a > 0) ? a + 1 : 0; }
    int twice() const noexcept { return CHECK(a > 0) ? 2 * a : 0; }
    int a = 1, b = 0;
};
template <int W> struct Machine {
    void make(int n);
    void copy(const Machine& o) { arena.reset(new Arena(*o.arena)); }
    std::unique_ptr<Arena> arena;
};
template <int W> inline void Machine<W>::make(int n) { arena.reset(new Arena(n)); }
inline int use(const Arena& x) { return x.get(); }
}
