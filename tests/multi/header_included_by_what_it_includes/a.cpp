#include "matrix.h"
#include "map.h"
int a() { return g::det(app::Map{}.m) + g::vec{1}.x; }
