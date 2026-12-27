// one.cpp leaves out the members' definitions, and C files follow it.
#include "box.h"
int one();
extern "C" int two(void);
extern "C" int three(void);
template <class T> concept HasParts = requires(const T& t) { { t.parts() } -> std::same_as<const box::Parts&>; };
static_assert(HasParts<box::Box<4>>);
int main() { box::Box<4> b; b.parts().n = 1; return b.parts().n + one() + two() + three() != 7; }
