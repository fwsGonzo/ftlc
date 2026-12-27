#include "point.h"
namespace app { int w1() { P a(1), b(2); auto m = a + b.v(); return (a != b) + (a != b.v()) + (m == P(3)); } }
