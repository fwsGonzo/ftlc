#define UNLIKELY(x) __builtin_expect(!!(x), 0)
#define TRACED
#define LEVEL 3
#include "memory.h"
int a();
int main() { Memory<4> m; Memory<8> n; return a() + int(*n.span<long>(3, 1)) + int(m.one<long>(1)) + traced() != 15; }
