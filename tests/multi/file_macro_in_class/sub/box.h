// __FILE__ in the class reads "sub/box.h" in one file and "sub/../sub/box.h" in the other: it is one class still.
#pragma once
inline int checked(bool ok, const char* file) { return ok && file[0] ? 1 : 0; }
class Box {
public:
    int get() const { return checked(true, __FILE__) + v; }
    int v = 3;
};
class User {
public:
    int use(const Box& b) const;
    int w = 2;
};
inline int User::use(const Box& b) const { return b.get() * w; }
