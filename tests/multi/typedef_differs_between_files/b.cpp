#include "glew.h"
static int h(int n, void* p) { return n + ++*static_cast<int*>(p); }
int second() { TextureProc f = h; return with_plain(f); }
