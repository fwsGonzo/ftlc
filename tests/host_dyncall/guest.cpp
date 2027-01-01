#include "calls.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#if !__has_attribute(dyncall) || !__has_cpp_attribute(ftlc::dyncall)
#error
#endif
#define PUBLIC extern "C" __attribute__((used, retain))
extern "C" [[ftlc::dyncall(9)]] unsigned char h_byte(signed char);
extern "C" long other(long);
// The same functions by address: ordinary calls, of the stubs that the compiler makes.
struct Inline {
    static void v(int a) { h_void(a); }
    static int i(int a, unsigned b) { return h_int(a, b); }
    static long e(long a, long b, long c, long d, long e, long f, long g, long h) { return h_eight(a, b, c, d, e, f, g, h); }
    static float f(float a, double b, int c) { return h_float(a, b, c); }
    static double d(double a, double b, double c, double d, double e, double f, double g, double h, long i) { return h_fps(a, b, c, d, e, f, g, h, i); }
    static two t(const char* s, unsigned long n) { return h_two(s, n); }
    static cell c(int a) { return h_cell(a); }
    static big b(int a) { return h_big(a); }
    static long l(long* p, int n) { return h_fill(p, n); }
    static unsigned char y(signed char a) { return h_byte(a); }
    static long n() { return h_none(); }
    static mixed m(int a) { return h_mixed(a); }
    static vec w(int a) { return h_vec(a); }
    static float o(int a) { return h_one(a); }
};
template <auto F> struct Pointer { static inline decltype(F) volatile p = F; };
template <auto F> [[gnu::always_inline]] inline auto at() { return Pointer<F>::p; }
struct Address {
    static void v(int a) { at<h_void>()(a); }
    static int i(int a, unsigned b) { return at<h_int>()(a, b); }
    static long e(long a, long b, long c, long d, long e, long f, long g, long h) { return at<h_eight>()(a, b, c, d, e, f, g, h); }
    static float f(float a, double b, int c) { return at<h_float>()(a, b, c); }
    static double d(double a, double b, double c, double d, double e, double f, double g, double h, long i) { return at<h_fps>()(a, b, c, d, e, f, g, h, i); }
    static two t(const char* s, unsigned long n) { return at<h_two>()(s, n); }
    static cell c(int a) { return at<h_cell>()(a); }
    static big b(int a) { return at<h_big>()(a); }
    static long l(long* p, int n) { return at<h_fill>()(p, n); }
    static unsigned char y(signed char a) { return at<h_byte>()(a); }
    static long n() { return at<h_none>()(); }
    static mixed m(int a) { return at<h_mixed>()(a); }
    static vec w(int a) { return at<h_vec>()(a); }
    static float o(int a) { return at<h_one>()(a); }
};
template <class H> __attribute__((always_inline)) inline long leaf(long x) { return H::i(int(x), 3) + x; }
template <class H> __attribute__((always_inline)) inline long ints(long x) {
    long a = x + 1, b = x * 3, c = x ^ 5, d = x - 9, e = x << 2, f = ~x, g = x * x, h = 7 - x, i = x | 64, j = x & 77, k = x * 11, l = x + 100;
    long s = 0;
    for (int n = 0; n < 4; n++) {
        s += H::e(a, b, c, d, e, f, g, h);
        a += H::i(int(b), unsigned(c)), b ^= i, c += j, d -= k, e += l, f ^= a;
        if (n & 1) H::v(int(a));
        g += h, h ^= H::i(int(j), unsigned(k)), i += s, j += f, k ^= g, l += H::n();
        H::i(1, 2);   // (its result is not read)
        s ^= H::e(l, k, j, i, h, g, f, e);
    }
    return s + a + b * 3 + c * 5 + d * 7 + e * 11 + f * 13 + g * 17 + h * 19 + i * 23 + j * 29 + k * 31 + l * 37;
}
template <class H> __attribute__((always_inline)) inline long floats(long x) {
    double a = double(x) + 0.5, b = a * 2, c = a - 3, d = a * a, e = b + c, f = d - 1, g = 1 / (d + 1), h = e * g;
    float p = float(x) * 1.25f, q = p + 1, r = p - 7;
    long n = x;
    for (int i = 0; i < 3; i++) {
        double t = H::d(a, b, c, d, e, f, g, h, n);
        q += H::f(p, t, i), r -= H::f(q, a, int(n)), p = q * 0.5f + r;
        a = b + t, b = c * 0.25, c = d + p, d = e - q, e = f + r, f = g * 2, g = h + 1, h = t * 0.125, n += i + long(t) % 1000;
    }
    return long(a + b * 2 + c * 3 + d * 4 + e * 5 + f * 6 + g * 7 + h * 8) + long(p + q * 2 + r * 3) + n;
}
template <class H> __attribute__((always_inline)) inline long structs(long x) {
    long s = 0;
    for (int i = 0; i < 3; i++) {
        two t = H::t("some text", 4 + unsigned(i));
        cell c = H::c(int(x) + i);
        big b = H::b(int(x) - i);
        s = s * 31 + t.n + t.p[2] + c.x * 5 - c.z + b.v[0] + b.v[1] * 3 + b.v[2] * 7 + H::y((signed char)(x - 100 * i));
    }
    return s;
}
// What the host writes is seen after the call, and what was stored before it is there for the host.
template <class H> __attribute__((always_inline)) inline long memory(long x) {
    long v[8];
    for (int i = 0; i < 8; i++) v[i] = x + i;
    long s = H::l(v, 8);
    for (long k : v) s = s * 7 + k;
    std::vector<long> w(20, x);
    v[3] = 1;
    s += H::l(w.data(), 20) + H::l(v, 4);
    std::string t = "length " + std::to_string(s);
    return s + w[19] + v[3] + long(H::t(t.c_str(), t.size()).n);
}
template <class H> __attribute__((always_inline)) inline long frames(long x) {
    volatile char pad[3000];
    for (int i = 0; i < 3000; i += 100) pad[i] = char(x + i);
    long s = H::i(int(x), 1);
    char b[64];
    snprintf(b, sizeof b, "%ld/%d", s, H::i(2, unsigned(x)));
    for (int i = 0; i < 3000; i += 100) s = s * 3 + pad[i];
    return s + long(strlen(b));
}
template <class H> __attribute__((always_inline)) inline long branches(long x) {
    if (x < 5) return x;
    long a = x * 3;
    if (x & 1) a += H::i(int(x), 8);
    switch (x & 3) {
        case 0: return H::i(int(a), 1);
        case 1: H::v(int(a)); break;
        case 2: a ^= H::n(); break;
        default: return a;
    }
    return a + H::i(int(a), unsigned(x));
}
// Values in fa0 and fa1 during calls that change none, one or both of them, also where the result is read in part or not.
template <class H> __attribute__((noinline)) double in_fa(double a, double b, int n) {
    H::v(n);
    double s = a * 3 + b;
    if (n & 1) s += double(H::m(n).n % 1000);
    a += s, b -= a;
    if (n & 2) s += H::w(n).x;
    s = s * 0.5 + a - b;
    H::w(n + 1), H::o(n), H::m(n);
    return s + a * 5 + b * 7 + H::o(n + 2) + H::m(n + 3).d;
}
template <class H> __attribute__((always_inline)) inline long partly(long x) {
    const double a = double(x) * 1.5, b = double(x) - 0.25;
    return long(64 * in_fa<H>(a, b, int(x)));
}
// The host knows what these give: a call by address can become an inline dyncall too, and then has the same mistakes.
PUBLIC double keep_mixed(double a, double b, int n) { return double(h_mixed(n).n % 1000) + a * 2 + b; }   // (writes fa0)
PUBLIC double keep_vec(double a, double b, int n) { return h_vec(n).x + a * 2 + b; }                      // (both)
PUBLIC double keep_tagged(double a, double b, int n) { return h_tagged(n).n + a * 2 + b; }                // (fa0)
PUBLIC double keep_one(double a, double b, int n) { return h_one(n) + a * 2 + b; }                        // (fa0)
PUBLIC double keep_unread(double a, double b, int n) { h_vec(n); return a * 2 + b; }
PUBLIC double keep_int(double a, double b, int n) { return h_int(n, 1) + a * 2 + b; }                     // (none)
// The value stays in fa0: the dyncall and the return are all there is.
PUBLIC double keep(double x) { h_none(); return x; }
#define BOTH(name) \
    PUBLIC long i_##name(long x) { return name<Inline>(x); } \
    PUBLIC long a_##name(long x) { return name<Address>(x); } \
    extern "C" __attribute__((root)) long r_##name(long x) { return name<Inline>(x); }
BOTH(leaf) BOTH(ints) BOTH(floats) BOTH(structs) BOTH(memory) BOTH(frames) BOTH(branches) BOTH(partly)
PUBLIC long other_file(long x) { return other(x) - x; }
// What the host calls while a dyncall of the others runs: fills the stack and all the registers.
PUBLIC long again(long x) {
    volatile long b[200];
    for (int i = 0; i < 200; i++) b[i] = -x - i;
    return ints<Inline>(b[7]) + floats<Inline>(x) + b[199];
}
int main() { puts("main"); return 0; }
