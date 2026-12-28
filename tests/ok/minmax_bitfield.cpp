// std::min and std::max of a variable and an enum bit-field: the bit-field's value, not the unit that holds it.
#include <algorithm>
enum P { None, Low, Medium, High };
enum class E : unsigned char { A, B, C };
struct Q { unsigned a : 7; P p : 3; unsigned i : 3; bool f : 1; E e : 2; bool g : 1; };
int calls;
Q& next(Q* q) { return q[calls++]; }
const P& larger(const P& a, const P& b) { return std::max(a, b); }
int main() {
    Q q{1, High, 5, true, E::B, true}, low{127, Low, 7, false, E::C, false};
    P m = None;
    m = std::max(m, q.p);
    if (m != High) return 1;
    m = None;
    if (std::max(q.p, m) != High || std::min(q.p, m) != None) return 2;
    m = High;
    m = std::min(m, low.p);
    if (m != Low) return 3;
    unsigned u = 0;
    if (std::max(u, q.i) != 5 || std::max(q.i, u) != 5) return 4;
    bool b = false;
    if (std::max(b, q.f) != true || std::min(q.f, b) != false) return 5;
    E e = E::A;
    if (std::max(e, low.e) != E::C || std::min(low.e, e) != E::A) return 6;
    if (std::max(q.p, low.p) != High || std::min(q.p, low.p) != Low) return 7;
    m = None;
    m = std::max(m, (calls += 0, q.p));
    if (m != High) return 8;
    Q both[2] = {low, q};
    m = None;
    m = std::max(m, next(both).p);
    if (m != Low || calls != 1) return 9;
    m = std::max(m, next(both).p);
    if (m != High || calls != 2) return 10;
    m = None;
    const P& r = std::max(m, larger(m, m));
    m = Medium;
    if (&r != &m || r != Medium) return 11;
    return 0;
}
