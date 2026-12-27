// LEVEL differs between the files. Each has its own static templates, enumerators and static functions, and a default
// argument that names one of them means the using file's. (Two libraries' builds for several CPUs do this.)
#pragma once
enum class Set { A = 1, B = 2 };
enum Tier { Low = 1, High = LEVEL * 3 };
template <int S = LEVEL> static constexpr int level() { return S; }
template <class T> static T scaled(T v) { return v * LEVEL; }
template <class T> static T scaled(T* v) { return *v; }
static constexpr int plain() { return LEVEL; }
template <class T, int N, int S = level()> struct Reg {
    using E = T;
    static constexpr int count = N, set = S;
    T v[N];
};
template <class T> using Reg1 = Reg<T, 1>;
template <class T, int S = High> struct Tiered { int s = S; };
namespace fs {
namespace impl {}
using namespace impl;
template <class T, int N, int S> struct Wrap { const T* p; };
namespace impl {
template <class T, int N, int S> Reg<T, N, S> load(Wrap<T, N, S> w) {
    Reg<T, N, S> r;
    for (int i = 0; i < N; i++) r.v[i] = w.p[i];
    return r;
}
}
// (impl's load is found here too, but this is another function.)
template <int N, int S = level(), class T> Reg<T, N, S> load(const T* p) { return load(Wrap<T, N, S>{p}); }
template <class R> R load(const typename R::E* p) { return load(Wrap<typename R::E, R::count, R::set>{p}); }
template <class T, int S = plain(), class... Ts> Reg<T, sizeof...(Ts) + 1, S> constant(T a, Ts... b) {
    const T c[] = {a, T(b)...};
    return load<sizeof...(Ts) + 1, S>(c);
}
}
static int sum() {
    int v = 5, x[4] = {1, 2, 3, 4};
    auto a = fs::load<Reg<int, 4>>(x);
    auto b = fs::load<4>(x);
    auto c = fs::constant(1, 2, 3);
    return level() + 10 * plain() + 100 * a.set + 1000 * b.set + 10000 * c.set + 100000 * Reg1<char>::set
        + 1000000 * (scaled(v) + scaled(&v) - 5) / 5 + 10000000 * (Tiered<int>{}.s / 3) + (a.v[3] + b.v[2] + c.v[1] - 9);
}
