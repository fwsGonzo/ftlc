#pragma once
typedef int (*TextureProc)(int, const void*);
inline int with_const(TextureProc f) { const int v = 5; return f(1, &v); }
