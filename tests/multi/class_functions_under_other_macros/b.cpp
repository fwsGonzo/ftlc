#define CHECK(x) __builtin_expect(!!(x), 0)
#include "arena.h"
int first();
r::Machine<8> other();
int main() {
    r::Machine<8> m, n = other();
    m.copy(n);
    m.arena.reset(new r::Arena(*m.arena));
    return !(first() == 13 && r::use(*m.arena) == 7 && r::use(r::Arena(4)) == 4);
}
