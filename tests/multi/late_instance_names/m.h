// late() is called by b.cpp with nothing explicit in a.cpp: its instance is made when a.cpp has ended, and names a.cpp's
// own functions and types all the same, before b.cpp's of the same names.
#pragma once
template <int W> struct Late {
    static int late(int);
    template <class... A> int each(A... a);
};
int touch();
