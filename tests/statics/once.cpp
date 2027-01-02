// Local statics initialized without a lock: once, again after an exception, and destroyed in reverse order.
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <string>
#include <vector>
#if defined __cpp_threadsafe_static_init != defined LOCKED
#error the macro does not say what the option does
#endif
static int made, failures, order[8], ended;
static void check(bool ok, int line) { if (!ok) std::printf("line %d\n", line), ++failures; }
#define CHECK(x) check(x, __LINE__)
static int next() { return ++made; }
struct Plain { int v; Plain() : v(next()) {} };
struct Ends {
    int id;
    explicit Ends(int i) : id(i) { ++made; }
    ~Ends() { order[ended++] = id; }
};
struct Last {
    ~Last() {
        if (ended != 4 || order[0] != 4 || order[1] != 3 || order[2] != 2 || order[3] != 1) std::printf("order\n"), std::_Exit(1);
    }
};
int number() { static int n = next(); return n; }
int& counter() { static int n = next() * 0; return ++n; }
Plain& plain() { static Plain p; return p; }
Ends& ends(int i) { static Ends e(i); return e; }
template <int N> Ends& each() { static Ends e(N); return e; }
Ends& outer() { static Ends e(each<2>().id + 1); return e; }
inline const std::string& text() { static const std::string s = std::string(40, 'x') + std::to_string(next()); return s; }
int tries;
struct Throws { int v; Throws() { if (++tries < 3) throw tries; v = tries; } ~Throws() {} };
Throws& throws() { static Throws t; return t; }
int list(int k) { static const std::vector<int> v = {next(), 7, 9}; static std::initializer_list<int> l = {next(), 8}; return v[k] + l.begin()[1]; }
int& ref() { static int& r = *new int(next()); return r; }
int tls() { static thread_local int t = next(); return t; }
struct Member { int f() { static int n = next(); return n; } int g = [] { static int n = next(); return n; }(); };
int many() { int s = 0; for (int i = 0; i < 100; ++i) s += number() + plain().v; return s; }
int main() {
    static Last last;
    int m = made;
    CHECK(number() == number() && made == m + 1);
    CHECK(counter() == 1 && counter() == 2 && made == m + 2);
    CHECK(&plain() == &plain() && made == m + 3);
    CHECK(many() == 100 * (number() + plain().v) && made == m + 3);
    CHECK(ends(1).id == 1 && ends(5).id == 1 && made == m + 4);
    CHECK(outer().id == 3 && outer().id == 3 && made == m + 6);
    CHECK(each<4>().id == 4 && made == m + 7);
    CHECK(text().size() == 41 && &text() == &text() && made == m + 8);
    for (int i = 1; i < 3; ++i)
        try { throws(); CHECK(false); } catch (int k) { CHECK(k == i); }
    CHECK(throws().v == 3 && throws().v == 3 && tries == 3);
    CHECK(list(1) == 15 && list(2) == 17 && made == m + 10);
    CHECK(&ref() == &ref() && made == m + 11);
    CHECK(tls() == tls() && made == m + 12);
    Member a, b;
    CHECK(a.f() == b.f() && a.g == b.g && made == m + 14);
    return failures != 0;
}
