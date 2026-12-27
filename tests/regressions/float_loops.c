// Loops over doubles and floats give the results of the same loops done one element at a time: overlapping arrays,
// sums in order, divisions by a value that stays the same, minimums with NaNs, negations and selects.
#include <math.h>
#include <string.h>
typedef unsigned long long u64;
enum { N = 41, PAD = 20, SIZE = N + 2 * PAD };
#define OPAQUE(x) __asm__ volatile("" : : "r"(&(x)) : "memory")   // one element at a time
#define EACH(X) \
    X(scale, double, r[i] = a[i] * k + 1, 0) \
    X(divide, double, r[i] = a[i] / k, 0) \
    X(dividef, float, r[i] = a[i] / k, 0) \
    X(absolute, double, r[i] = fabs(a[i]) - k, 0) \
    X(negate, double, r[i] = -a[i], 0) \
    X(choose, double, r[i] = n > 7 ? a[i] : k, 0) \
    X(clamp, double, r[i] = a[i] < k ? a[i] : k, 0) \
    X(update, double, r[i] += a[i] / k, 0) \
    X(least, double, s = a[i] < s ? a[i] : s, 1) \
    X(least2, double, s = s < a[i] ? s : a[i], 1) \
    X(most, double, s = a[i] > s ? a[i] : s, 1) \
    X(sum, double, s += a[i], 1) \
    X(sumf, float, s += a[i], 1) \
    X(dot, double, s += a[i] * r[i], 1) \
    X(sumabs, double, s += fabs(a[i]) / k, 1)
#define DEFINE(name, T, body, reduces) \
    __attribute__((noinline)) static T name(T* r, const T* a, T k, int n) { \
        T s = 100; \
        for (int i = 0; i < n; i++) body; \
        return s; \
    } \
    __attribute__((noinline)) static T name##_ref(T* r, const T* a, T k, int n) { \
        T s = 100; \
        for (int i = 0; i < n; i++) { \
            body; \
            OPAQUE(s); \
        } \
        return s; \
    }
EACH(DEFINE)
#define SAME(x, y) (isnan(x) ? isnan(y) : !isnan(y) && x == y && !signbit(x) == !signbit(y))
#define CHECK(name, T, body, reduces) \
    ++test; \
    for (int special = 0; special < 2; special++) \
        for (int n = 0; n <= N; n++) \
            for (int d = -PAD; d <= PAD; d++) { \
                T x[SIZE], y[SIZE]; \
                for (int i = 0; i < SIZE; i++) x[i] = (T)((i * 37 % 101 - 50) / (T)7), y[i] = x[i]; \
                if (special) x[PAD + 3] = y[PAD + 3] = NAN, x[PAD + 9] = y[PAD + 9] = (T)-0.0, x[PAD + 14] = y[PAD + 14] = NAN; \
                T p = name(x + PAD + d, x + PAD, (T)49.3, n), q = name##_ref(y + PAD + d, y + PAD, (T)49.3, n); \
                if (!SAME(p, q)) return test; \
                for (int i = 0; i < SIZE; i++) \
                    if (!SAME(x[i], y[i])) return 100 + test; \
            }
int main(void) {
    int test = 0;
    EACH(CHECK)
    return 0;
}
