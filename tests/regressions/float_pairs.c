// Neighbouring doubles that become one vector operation give what each gives alone: negative zeros and NaNs too.
#include <math.h>
#include <string.h>
typedef unsigned long long u64;
static u64 bits(double x) { u64 u; memcpy(&u, &x, 8); return u; }
#define PAIR(name, expr) \
    __attribute__((noinline)) static void name(double* r, const double* a, const double* b) { \
        double x, y; \
        { double p = a[0], q = b[0]; (void)q; x = expr; } \
        { double p = a[1], q = b[1]; (void)q; y = expr; } \
        r[0] = x, r[1] = y; \
    } \
    __attribute__((noinline)) static double name##_one(double p, double q) { (void)q; return expr; }
#define LIST(X) \
    X(neg, -p * 2) X(mag, fabs(p) + q) X(magonly, fabs(p)) X(negonly, -p) X(root, sqrt(p) + q) \
    X(least, p < q ? p : q) X(most, p > q ? p : q) X(least2, q < p ? q : p) X(most2, q > p ? q : p) \
    X(lib_least, fmin(p, q)) X(lib_most, fmax(p, q)) X(mix, (p < q ? p : q) * 3 - fabs(q))
LIST(PAIR)
__attribute__((noinline)) static void gemm(int m, double k, const double* a, const double* b, double* c) {
    for (int j = 0; j < 4; j++)
        for (int i = 0; i < 4; i++) {
            double s = 0;
            for (int l = 0; l < m; l++) s += a[l * 4 + i] * b[l * 4 + j];
            c[j * 4 + i] += k * s;
        }
}
__attribute__((noinline)) static double sum2(const double* a, const double* b, int n) {
    double s = 0, t = 0;
    for (int i = 0; i < n; i++) s += a[2 * i] * b[i], t += a[2 * i + 1] * b[i];
    return s - 3 * t;
}
int main(void) {
    static const double v[] = {0.0, -0.0, 1.5, -2.25, INFINITY, -INFINITY, NAN, 1e-310, 9};
    enum { N = sizeof v / sizeof *v };
    double a[2], b[2], r[2];
    int test = 0;
#define CHECK(name, expr) \
    ++test; \
    for (int i = 0; i < N * N; i++) \
        for (int j = 0; j < N * N; j++) { \
            a[0] = v[i % N], a[1] = v[i / N], b[0] = v[j % N], b[1] = v[j / N]; \
            name(r, a, b); \
            for (int k = 0; k < 2; k++) { \
                double w = name##_one(a[k], b[k]); \
                if (isnan(w) ? !isnan(r[k]) : bits(w) != bits(r[k])) return test; \
            } \
        }
    LIST(CHECK)
    double x[80], y[80], c[16], want[16];
    for (int i = 0; i < 80; i++) x[i] = i % 7 - 3, y[i] = i % 5 - 2;
    for (int m = 0; m <= 20; m++) {
        for (int i = 0; i < 16; i++) {
            long s = 0;
            for (int l = 0; l < m; l++) s += (long)x[l * 4 + i % 4] * (long)y[l * 4 + i / 4];
            c[i] = i, want[i] = i + 2 * s;
        }
        gemm(m, 2, x, y, c);
        long s = 0, t = 0;
        for (int i = 0; i < 16; i++)
            if (c[i] != want[i]) return 50;
        for (int i = 0; i < m; i++) s += (long)x[2 * i] * (long)y[i], t += (long)x[2 * i + 1] * (long)y[i];
        if (sum2(x, y, m) != s - 3 * t) return 51;
    }
    return 0;
}
