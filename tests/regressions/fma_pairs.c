// Fused multiply-adds of neighbouring elements, which can become one vector operation.
// With -mfma on x86-64 they are single instructions. Each result is compared with one computed alone.
#include <math.h>
__attribute__((noinline)) static double one(double a, double b, double c) { return fma(a, b, c); }
__attribute__((noinline)) static float onef(float a, float b, float c) { return fmaf(a, b, c); }
#if defined(__x86_64__)
__attribute__((target("avx2,fma")))
#endif
__attribute__((noinline)) static void pair(double* r, const double* a, const double* b, const double* c) {
    double x = fma(a[0], b[0], c[0]), y = fma(a[1], b[1], c[1]);
    r[0] = x, r[1] = y;
}
#if defined(__x86_64__)
__attribute__((target("avx2,fma")))
#endif
__attribute__((noinline)) static void loop(double* r, float* f, const double* a, const float* g, int n) {
    for (int i = 0; i < n; i++) r[i] = fma(a[i], a[i], r[i]);
    for (int i = 0; i < n; i++) f[i] = fmaf(g[i], g[i], f[i]);
}
int main(void) {
#if defined(__x86_64__)
    if (!__builtin_cpu_supports("fma") || !__builtin_cpu_supports("avx2")) return 0;
#endif
    double a[19], c[19], r[2], want[19];
    float g[19], f[19], wantf[19];
    for (int i = 0; i < 19; i++) a[i] = 1 + i / 3.0, g[i] = (float)a[i];
    pair(r, a, a + 3, a + 7);
    if (r[0] != one(a[0], a[3], a[7]) || r[1] != one(a[1], a[4], a[8])) return 1;
    for (int n = 0; n <= 19; n++) {
        for (int i = 0; i < 19; i++) {
            c[i] = i * 0.1, f[i] = (float)c[i];
            want[i] = i < n ? one(a[i], a[i], c[i]) : c[i], wantf[i] = i < n ? onef(g[i], g[i], f[i]) : f[i];
        }
        loop(c, f, a, g, n);
        for (int i = 0; i < 19; i++)
            if (c[i] != want[i] || f[i] != wantf[i]) return 2;
    }
    return 0;
}
