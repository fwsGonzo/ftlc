// T x(n::base<int>::m); defines a variable when m is a value, and declares a function when it is a type.
#include <limits>
#include <mutex>
#include <string>

struct G {
    int& r;
    G(int& x) : r(x) { ++r; }
};
namespace n {
template <class M> struct base {
    using type = int;
    M m{};
    static inline M s{};
    struct in {
        using type = int;
        static inline M s{};
    };
};
template <class M> using alias = base<M>;
struct plain {
    template <class M> struct tm {
        using type = M;
        static inline M s{};
    };
};
}

struct D : n::base<int> {
    int near() { G g(n::base<int>::m); return m; }
    int global() { G g(::n::base<int>::m); return m; }
};
template <class T> struct E : n::base<T> {
    int get() { G g(n::base<T>::m); return this->m; }
};
template <class T> struct F {
    int type(T::template tm<int>::type x) { return x; }
    int value() { int v(T::template tm<char>::s); return v; }
};
struct Locked : n::base<std::mutex> {
    void lock() { std::lock_guard<std::mutex> l(n::base<std::mutex>::m); }
};

int digits(std::numeric_limits<int>::digits);
int f(n::base<int>::type);
int g(n::base<int>::in::type x, int);
int h(n::plain::tm<int>::type);
int k(::n::base<int>::type*);

int main() {
    D d;
    if (d.near() != 1 || d.global() != 2) return 1;
    if (E<int>().get() != 1 || F<n::plain>().type(0) || F<n::plain>().value()) return 6;
    Locked().lock();
    G a(n::base<int>::s), b(n::alias<int>::s);
    if (n::base<int>::s != 2) return 2;
    G c(n::base<int>::in::s);
    if (n::base<int>::in::s != 1) return 3;
    G e(n::plain::tm<int>::s);
    if (n::plain::tm<int>::s != 1) return 4;
    std::string::size_type end(std::basic_string<char>::npos);
    if (end != std::string::npos || digits != 31) return 5;
    int f2(n::base<int>::type);
    return f(1) + g(1, 1) + h(1) + k(nullptr) + f2(1);
}

int f(n::base<int>::type) { return 0; }
int f2(n::base<int>::type) { return 0; }
int g(n::base<int>::in::type, int) { return 0; }
int h(n::plain::tm<int>::type) { return 0; }
int k(::n::base<int>::type*) { return 0; }
