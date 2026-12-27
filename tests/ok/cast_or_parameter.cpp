// T x(U(...)) is an object when the parentheses can only hold a value, and a function when they can be a parameter.
#include <string>
#include <type_traits>
typedef unsigned u32;
struct E { int v; };
struct V { long v; V(long a, long b = 100) : v(a * 1000 + b) {} };
int f(int a) { return a * 10; }
template <class T> struct S { static constexpr int v = 6; };
template <int... N> int count() { int n(int(sizeof...(N))); return n; }
int main() {
    E e{5}; int k = 3; double d = 9.5; int* p = &k; int** pp = &p; int arr[3] = {7, 8, 9};
    V a(int(int(k) + 1)), b(int(int(int(k) + 1))), c(int(u32(k) + 1)), g(int(u32(e.v))), h(int(sizeof(char)));
    V i(int(*p) + 2), j(int(int(*p) + 2)), l(int(**pp + 1)), m(int(&k - p)), n(int(f(3))), o(int(f(int(k) + 1)));
    V q(int(arr[1] + 1)), r(int((k) + 1)), s(int((int)d)), t(int((e.v))), u(int(+k)), w(int(true));
    V x(int(int(S<int>::v))), y(int(int(std::string("ab").size()))), z(int([] { return 3; }())), aa(int(decltype(k)(k + 1)));
    V ab(int(int(k)) > 2), ac(double(int(d) / 2)), ad(int(int{k}));
    if (a.v != 4100 || b.v != 4100 || c.v != 4100 || g.v != 5100 || h.v != 1100) return 1;
    if (i.v != 5100 || j.v != 5100 || l.v != 4100 || m.v != 100 || n.v != 30100 || o.v != 40100) return 2;
    if (q.v != 9100 || r.v != 4100 || s.v != 9100 || t.v != 5100 || u.v != 3100 || w.v != 1100) return 3;
    if (x.v != 6100 || y.v != 2100 || z.v != 3100 || aa.v != 4100 || ab.v != 1100 || ac.v != 4100 || ad.v != 3100) return 4;
    if (count<>() != 0 || count<1, 2>() != 2) return 5;
    V f1(int(k)), f2(int(int(k))), f3(int(*p)), f4(int(arr[1])), f5(int (*)(int)), f6(int (&x)[3]), f7(int(int)), f8(int());
    static_assert(std::is_same_v<decltype(f1), V(int)> && std::is_same_v<decltype(f2), V(int (*)(int))>);
    static_assert(std::is_same_v<decltype(f3), V(int*)> && std::is_same_v<decltype(f4), V(int*)>);
    static_assert(std::is_same_v<decltype(f5), V(int (*)(int))> && std::is_same_v<decltype(f6), V(int (&)[3])>);
    static_assert(std::is_same_v<decltype(f7), V(int (*)(int))> && std::is_same_v<decltype(f8), V(int (*)())>);
}
