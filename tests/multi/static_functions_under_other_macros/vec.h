#pragma once
namespace g { template <class T> struct vec { T x; }; template <class T> bool operator==(const vec<T>& a, const vec<T>& b) { return a.x == b.x; } template <class T> bool operator!=(const vec<T>& a, const vec<T>& b) { return !(a == b); } }
namespace app { using V = g::vec<double>; }
