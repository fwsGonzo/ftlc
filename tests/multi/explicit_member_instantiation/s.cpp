#include "m.h"
static int bias = 10;
static int local_time(int id) { return id + bias; }
namespace { int hidden(int id) { return 100 * id; } struct Tag { int v = 1000; }; }
template <int W> static int sys_time(int x) { Tag t; return local_time(x) + hidden(x) + t.v; }
template <int W> int Machine<W>::setup(int b) { install(sys_time<W>); return h(b); }
template <int W> int Machine<W>::setup(int b, bool twice) const { return local_time(b) * (twice ? 2 : 1); }
template <int W> int Timer<W>::now() { return local_time(W); }
template int Machine<4>::setup(int);
template int Machine<8>::setup(int);
template int Machine<4>::setup(const int, bool) const;
template struct Timer<4>;
