// b.cpp reads this header under another macro, so the program has its static operators twice: each file sees its own.
#pragma once
#include "vec.h"
#ifdef EXTRA
inline int extra() { return EXTRA; }
#endif
namespace app {
struct P { double x; V v() const { return V{x}; } explicit P(double d) : x(d) {} P(const V& w) : x(w.x) {} };
static inline bool operator == (const P& a, const P& b) noexcept { return a.v() == b.v(); }
static inline bool operator != (const P& a, const P& b) noexcept { return a.v() != b.v(); }
static inline bool operator == (const P& a, const V& b) noexcept { return a.v() == b; }
static inline bool operator != (const P& a, const V& b) noexcept { return a.v() != b; }
static inline P operator + (const P& a, const V& b) noexcept { return P(a.x + b.x); }
}
