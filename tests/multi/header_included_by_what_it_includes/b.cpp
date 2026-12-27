#include "map.h"
int a();
int main() { g::vec v{VEC_ONE + 1}; return a() + v.x + g::inv(app::Map{}.m) + g::det({}) != 7; }
