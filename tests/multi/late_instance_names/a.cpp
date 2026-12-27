#include "m.h"
int scale(double v) { return int(v * 100); }
static int scale(int v) { return v * 10; }
static int scale(const char*) { return 7; }
namespace { struct Tag { int v = 1000; }; int hidden(int x) { return x + 1; } }
template <class T> struct Kind { static constexpr int value = 1; };
template <> struct Kind<char> { static constexpr int value = 5; };
template <int W> int Late<W>::late(int x) { Tag t; return scale(x) + scale("s") + hidden(x) + t.v + scale(0.5) + W; }
template <int W> template <class... A> int Late<W>::each(A... a) {
    int r = 0;
    ([&] {
        if constexpr (Kind<A>::value == 5) r += scale("c");
        else r += scale(a) + scale(char(a)) - scale(a) + Kind<A>::value;   // (b.cpp's scale(char) is not seen)
    }(), ...);
    return r;
}
int touch() { return Late<1>::late(1) + Late<1>{}.each(1, 'c'); }
template struct Late<2>;
template int Late<2>::each(int, char);
