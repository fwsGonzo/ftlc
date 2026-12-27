// UNLIKELY expands differently in the two files, so the definition of span does as well: they are one template.
#pragma once
#include <cstddef>
#ifndef UNLIKELY
#define UNLIKELY(x) __builtin_expect((x), 0)
#endif
#ifdef TRACED
inline int traced() { return LEVEL; }
#endif
template <int W> struct Memory {
    template <typename T> T* span(int at, size_t n, size_t max = 16ul << 20) const;
    template <typename T, size_t N> T* span(int at, size_t max = 16) const { return span<T>(at, N, max); }
    template <typename T> T one(int at) const;
    mutable long data[8] = {1, 2, 3, 4};
};
template <int W>
template <typename T> inline
T* Memory<W>::span(int at, size_t count, size_t max) const { if (UNLIKELY(count > max)) return nullptr; return (T*)&data[at]; }
template <int W>
template <typename T> inline
T Memory<W>::one(int at) const { return *span<T>(at, 1); }
