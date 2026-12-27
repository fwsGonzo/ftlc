#include "make.h"
template <class T> T* make_new() { return new T; }
template <class T> class Register {
    static auto instantiate() { return &make_new<T>; }
};
