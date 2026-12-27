#include "pointers.h"
#include <pthread.h>
#include <string.h>

static Api api;
static Counters block(void* cpu, uint64_t count, uint64_t max, uint64_t pc) {
    char text[4];
    api.fill(text, 'x', sizeof text);
    if (memcmp(text, "xxxx", 4)) return (Counters){0, 0};
    for (int k = 0; k < 4; ++k) api.store(cpu, pc + k, api.load(cpu, pc + k) + 1);
    api.calls[1](cpu);
    if (api.root(16) != 4 || api.negate(5) != -5) return (Counters){0, 0};
    return (Counters){count + 4, max - 1};
}
Block translate(const Api* a) {
    api = *a;
    return block;
}

static Vec3 scale(Vec3 v, float by) { return (Vec3){v.x * by, v.y * by, v.z * by}; }
static Mixed mixed(Mixed m, long a, long b, long c, long d, long e, Mixed n) {
    return (Mixed){m.at + n.at + a + b + c + d + e, m.id - n.id};
}
static Small small(Small s) { return (Small){s.c, s.b, s.a}; }
static Large large(Large l, int by) {
    for (int k = 0; k < 5; ++k) l.v[k] *= by;
    return l;
}
static const int* pick(const int* a, const int* b, bool first) { return first ? a : b; }
static long double wide(long double v, int by) { return v * by; }
static long many(long a, long b, long c, long d, long e, long f, long g, long h, long i, long j, long k, long l, long m,
                 long n, long o, long p, long q, double r, double s, double t, double u, double v, double w, double x,
                 double y, double z) {
    return a + 2 * b + 3 * c + 4 * d + 5 * e + 6 * f + 7 * g + 8 * h + 9 * i + 10 * j + 11 * k + 12 * l + 13 * m
        + 14 * n + 15 * o + 16 * p + 17 * q + (long)(r + s + t + u + v + w + x + y * 2 + z * 3);
}
void shapes(Shapes* s) { *s = (Shapes){scale, mixed, small, large, pick, wide, many}; }
long check_shapes(const Shapes* s) {
    Vec3 v = s->scale((Vec3){1, 2, 3}, 2);
    Mixed m = s->mixed((Mixed){0.5, 9}, 1, 2, 3, 4, 5, (Mixed){0.25, 4});
    Small t = s->small((Small){1, -2, 3});
    Large l = s->large((Large){{1, 2, 3, 4, 5}}, 3);
    int a = 1, b = 2;
    return (v.x == 2 && v.y == 4 && v.z == 6) + (m.at == 15.75 && m.id == 5) + (t.a == 3 && t.b == -2 && t.c == 1)
        + (l.v[0] == 3 && l.v[4] == 15) + (s->pick(&a, &b, true) == &a && s->pick(&a, &b, false) == &b)
        + (s->wide(1.5L, 3) == 4.5L)
        + (s->many(1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1) == 182);
}

Vec3 add(Vec3 a, Vec3 b) { return (Vec3){a.x + b.x, a.y + b.y, a.z + b.z}; }
Large make_large(long v) { return (Large){{v, v + 1, v + 2, v + 3, v + 4}}; }
int sum(int n, int (*f)(void*, int), void* data) {
    int r = 0;
    for (int k = 0; k < n; ++k) r += f(data, k);
    return r;
}
struct Job {
    int (*f)(int);
    int v;
};
static void* run(void* p) {
    struct Job* j = p;
    j->v = j->f(j->v);
    return 0;
}
int on_thread(int (*f)(int), int v) {
    struct Job j = {f, v};
    pthread_t t;
    if (pthread_create(&t, 0, run, &j) || pthread_join(t, 0)) return -1;
    return j.v;
}
int (*echo(int (*f)(int)))(int) { return f; }
int same_twice(int v) { return 2 * v; }
int shared_count = 3;
const char* const shared_names[] = {"zero", "one"};
const Vec3 shared_corner = {1, 2, 3};
void count_shared(void) { ++shared_count; }
int call_named(int v) { return named_twice(v); }
