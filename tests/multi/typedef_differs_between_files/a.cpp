// Two headers that no file reads together declare one typedef name differently: each file has its own.
#include "glext.h"
static int g(int n, const void* p) { return n + *static_cast<const int*>(p); }
int first() { TextureProc f = g; return with_const(f); }
