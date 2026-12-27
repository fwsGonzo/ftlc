#define CHECK(x) __builtin_expect((x), 0)
#include "arena.h"
int first() { r::Machine<8> m; m.make(3); return r::use(*m.arena) + m.arena->twice() + m.arena->next(); }
