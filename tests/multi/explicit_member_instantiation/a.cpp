#include "m.h"
static int bias = 5;
static int local_time(int) { return bias; }
namespace { int hidden(int) { return 7; } struct Tag { int v = 3; }; }
int a() { Machine<8> m; Tag t; return m.setup(1) + local_time(1) + hidden(1) + t.v; }
