// `const T p[n]` keeps its const where T is a class template's instance that the declaration completes.
template <class T> struct Vec { T x; };
using VecF = Vec<float>;
typedef Vec<int> VecI;

template <class T> int points_to_const(T*) { return 0; }
template <class T> int points_to_const(const T*) { return 1; }

int alias(const VecF p[]) { return points_to_const(p); }
int typedefed(const VecI p[4]) { return points_to_const(p); }
int direct(const Vec<char> p[4]) { return points_to_const(p); }
int east(Vec<short> const p[4]) { return points_to_const(p); }
int plain(Vec<long> p[4]) { return points_to_const(p); }

int main() {
    const VecF f[4] = {};
    const VecI i[4] = {};
    const Vec<char> c[4] = {};
    const Vec<short> s[4] = {};
    Vec<long> l[4] = {};
    return !(alias(f) && typedefed(i) && direct(c) && east(s) && !plain(l));
}
