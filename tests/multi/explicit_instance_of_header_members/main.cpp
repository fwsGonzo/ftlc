// Explicit instances whose members, in a header, make instances of a function that only made.cpp defines.
#include "make.h"
int main() { return make_new<Cat>()->legs + make_new<Bird>()->legs != 6; }
