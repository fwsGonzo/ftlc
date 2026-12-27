#pragma once
typedef int (*TextureProc)(int, void*);
inline int with_plain(TextureProc f) { int v = 7; return f(1, &v); }
