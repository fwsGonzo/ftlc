// Array designators in C++, as g++ and clang++ have them, beside lambdas, which start with a bracket as well.
#include <initializer_list>
struct P { int x, y; };
enum Op { Stop, Add, Twice, Ops };
template <int W> int run(const int* code) {
    static constexpr void* labels[] = {
        [Stop] = &&stop,
        [Add] = &&add,
        [Twice] = &&twice,
    };
    static_assert(sizeof(labels) / sizeof(*labels) == Ops);
    int r = 0;
    goto *labels[*code];
add: r += W; goto *labels[*++code];
twice: r *= 2; goto *labels[*++code];
stop: return r;
}
constexpr int table[8] = { [0] = 1, [Twice + 1] = 7, [5] = { 9 } };
static_assert(table[0] == 1 && table[1] == 0 && table[3] == 7 && table[5] == 9 && table[7] == 0);
template <class F> int call(F f) { return f(1); }
struct Calls { int (*f[3])(int); };
int main() {
    int code[] = { Add, Twice, Add, Stop }, k = 4;
    P ps[3] = { [0] = { 1, 2 }, [2] = { .x = 5, .y = k } };
    char kinds[256] = { ['a'] = 1, ['z'] = 2 };
    Calls c = { { [](int x) { return x; }, [](int x) -> int { return x + 1; }, [] [[maybe_unused]] (int x) { return x + 2; } } };
    auto l = { call([k](int x) { return x + k; }), call([&](int x) { return x * k; }), call([m = k](int x) { return m - x; }) };
    int s = 0;
    for (int v : l) s += v;
    return !(run<3>(code) == 9 && ps[0].y == 2 && ps[1].x == 0 && ps[2].x == 5 && ps[2].y == 4 && kinds['a'] == 1 && kinds['z'] == 2
             && kinds['b'] == 0 && c.f[0](1) + c.f[1](1) + c.f[2](1) == 6 && s == 12);
}
