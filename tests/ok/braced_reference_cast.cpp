// T&{list}, named by an alias, makes a T of the whole list, as protobuf's ConstStringParam{data, size} does.
#include <string>
#include <vector>
using Str = const std::string&;
using StrR = std::string&&;
struct P { int a, b; P(int x, int y = 7) : a(x), b(y) {} };
struct Agg { int a, b; };
struct Derived : P { Derived() : P(8, 9) {} };
using PC = const P&;
using AggC = const Agg&;
using VecC = const std::vector<int>&;
using ArrC = const int (&)[3];
using LongC = const long&;
size_t len(Str s) { return s.size(); }
size_t rlen(StrR s) { return s.size(); }
int val(PC p) { return p.a * 10 + p.b; }
int val(AggC p) { return p.a * 10 + p.b; }
template <class T, class... A> int make(A... a) { const T& t = T{a...}; return val(t); }
int main() {
    const char* s = "abcdefgh";
    size_t n = 3;
    if (len(Str{s, n}) != 3 || rlen(StrR{s, n}) != 3 || len(Str{s}) != 8 || len(Str{}) != 0 || len(Str{4, 'x'}) != 2) return 1;
    if (val(PC{1, 2}) != 12 || val(PC{4}) != 47 || val(AggC{3, 4}) != 34 || val(AggC{3}) != 30) return 2;
    if (VecC{5, 6}.size() != 2 || VecC{}.size() != 0 || ArrC{1, 2, 3}[2] != 3 || LongC{5} != 5) return 3;
    P p(1, 1);
    Derived d;
    std::string str = "same";
    if (&PC{p} != &p || &PC{d} != &d || &Str{str} != &str) return 4;   // (these refer to the object itself)
    if (make<PC>(6, 5) != 65 || make<AggC>(6, 4) != 64) return 5;
    return 0;
}
