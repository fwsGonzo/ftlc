#define CHECK(x) (x)
#include "arena.h"
r::Machine<8> other() { r::Machine<8> m; m.make(7); return m; }
