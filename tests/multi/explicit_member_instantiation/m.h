// s.cpp defines Machine's setup and Timer's members and instantiates them explicitly. They see that file's own static
// functions and unnamed namespace, though the files that call them come later and have others of the same names.
#pragma once
template <int W> struct Machine {
    using handler = int (*)(int);
    int setup(int);
    int setup(int, bool) const;
    static inline handler h;
    static int install(handler f) { h = f; return 0; }
};
template <int W> struct Timer { int now(); int inline_one() { return W; } };
