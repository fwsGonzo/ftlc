// LEVEL differs between the files, and with it what the typedefs and the enumerator are: each file has its own.
#pragma once
template <int N> struct Reg { float v[N]; };
enum { lanes = LEVEL * 4 };
using Wide = Reg<lanes>;
typedef decltype(sizeof(0)) Size;
template <int Tag> struct Gen {
    Size lanes_of() const { return sizeof(Wide) / sizeof(float); }
};
