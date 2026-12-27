#include "memory.h"
int a() { Memory<4> m; return int(*m.span<long>(1, 2)) + int(*m.span<long, 2>(2)) + int(m.one<long>(0)); }
