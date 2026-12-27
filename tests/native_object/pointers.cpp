// Function pointers in both directions: C calls this program's, and this program calls C's with classes by value.
#include "pointers.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

#define CHECK(x) \
    if (!(x)) return std::printf("pointers.cpp:%d: %s\n", __LINE__, #x), 1

struct Cpu {
    std::vector<uint8_t> memory = std::vector<uint8_t>(64);
    int calls = 0;
};
static void (*calls[])(void*) = {nullptr, [](void* cpu) { ++static_cast<Cpu*>(cpu)->calls; }};

static Vec3 scale(Vec3 v, float by) { return {v.x * by, v.y * by, v.z * by}; }
static Mixed mixed(Mixed m, long a, long b, long c, long d, long e, Mixed n) {
    return {m.at + n.at + a + b + c + d + e, m.id - n.id};
}
static Small small(Small s) { return {s.c, s.b, s.a}; }
static Large large(Large l, int by) {
    for (long& v : l.v) v *= by;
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

static int twice(int v) { return 2 * v; }
static int half(int v) { return v / 2; }
static int next(int v) { return v + 1; }
static int minus(int v) { return -v; }
static int square(int v) { return v * v; }
static int zero(int) { return 0; }

static int parse(void* data, int k) {
    try {
        if (k % 2) throw std::runtime_error("odd");
        return k;
    } catch (const std::exception& e) {
        return *static_cast<int*>(data) += int(std::strlen(e.what())), 0;
    }
}
// C calls back while an exception is on its way through here.
struct CallsBack {
    int& caught;
    int& total;
    ~CallsBack() { total = sum(6, parse, &caught); }
};
static int unwinding(int& caught, int& total) {
    try {
        CallsBack c{caught, total};
        throw std::string("outer");
    } catch (const std::string& s) {
        return int(s.size());
    }
}

namespace exported { extern "C" int named_twice(int v) { return v * 2; } }

int main() {
    Api api{};
    api.load = [](void* cpu, uint64_t at) -> uint8_t { return static_cast<Cpu*>(cpu)->memory.at(at); };
    api.store = [](void* cpu, uint64_t at, uint8_t v) { static_cast<Cpu*>(cpu)->memory.at(at) = v; };
    api.root = [](float v) { return std::sqrt(v); };
    api.negate = [](int8_t v) -> int8_t { return int8_t(-v); };
    api.calls = calls;
    api.fill = memset;
    std::vector<Block> blocks{translate(&api), [](void*, uint64_t, uint64_t, uint64_t) { return Counters{7, 8}; }};
    Cpu cpu;
    uint64_t count = 0, max = 1000;
    for (int k = 0; k < 1000; ++k) {
        Counters c = blocks[0](&cpu, count, max, 8);
        count = c.count, max = c.max;
    }
    CHECK(count == 4000 && max == 0 && cpu.calls == 1000);
    CHECK(cpu.memory[7] == 0 && cpu.memory[8] == uint8_t(1000) && cpu.memory[11] == uint8_t(1000) && cpu.memory[12] == 0);
    Counters own = blocks[1](&cpu, 0, 0, 0);
    CHECK(own.count == 7 && own.max == 8);

    const Shapes ours{scale, mixed, small, large, pick, wide, many};
    Shapes theirs;
    shapes(&theirs);
    CHECK(check_shapes(&ours) == 7);
    CHECK(check_shapes(&theirs) == 7);
    for (const Shapes* s : {&ours, const_cast<const Shapes*>(&theirs)}) {
        Vec3 v = s->scale({1, 2, 3}, 2);
        CHECK(v.x == 2 && v.y == 4 && v.z == 6);
        Mixed m = s->mixed({0.5, 9}, 1, 2, 3, 4, 5, {0.25, 4});
        CHECK(m.at == 15.75 && m.id == 5);
        Small t = s->small({1, -2, 3});
        CHECK(t.a == 3 && t.b == -2 && t.c == 1);
        Large l = s->large({{1, 2, 3, 4, 5}}, 3);
        CHECK(l.v[0] == 3 && l.v[4] == 15);
        int a = 1, b = 2;
        CHECK(s->pick(&a, &b, true) == &a && s->pick(&a, &b, false) == &b);
        CHECK(s->wide(1.5L, 3) == 4.5L);
        CHECK(s->many(1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1) == 182);
    }
    Vec3 v = add({1, 2, 3}, {10, 20, 30});
    CHECK(v.x == 11 && v.y == 22 && v.z == 33);
    Large l = make_large(5);
    CHECK(l.v[0] == 5 && l.v[4] == 9);

    int (*fns[])(int) = {twice, half, next, minus, square, zero, same_twice, echo(same_twice), echo(twice)};
    const int want[] = {20, 5, 11, -10, 100, 0, 20, 20, 20};
    for (int k = 0; k < 9; ++k) {
        CHECK(fns[k](10) == want[k]);
        CHECK(echo(fns[k])(10) == want[k]);
        CHECK(on_thread(fns[k], 10) == want[k]);
    }
    CHECK(echo(twice) == twice && echo(nullptr) == nullptr);

    // Its variables, by name and from tables.
    static int* const counts[] = {nullptr, &shared_count};
    static const char* const* const second = shared_names + 1;
    CHECK(shared_count == 3 && counts[1] == &shared_count);
    count_shared();
    CHECK(shared_count == 4 && *counts[1] == 4);
    shared_count = 7;
    count_shared();
    CHECK(*counts[1] == 8 && !std::strcmp(shared_names[0], "zero") && !std::strcmp(*second, "one"));
    CHECK(call_named(21) == 42);
    CHECK(!nowhere);
    if (nowhere) nowhere(1);
    CHECK(shared_corner.x == 1 && shared_corner.z == 3 && add(shared_corner, shared_corner).y == 4);

    int caught = 0, total = 0;
    CHECK(sum(6, parse, &caught) == 6 && caught == 9);
    caught = 0;
    CHECK(unwinding(caught, total) == 5 && total == 6 && caught == 9);
}
