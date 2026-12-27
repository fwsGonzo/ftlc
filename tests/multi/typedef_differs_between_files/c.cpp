#include "glext.h"
int first();
int second();
static int k(int n, const void*) { return n; }
int main() { TextureProc f = k; return !(first() == 6 && second() == 9 && with_const(f) == 1); }
