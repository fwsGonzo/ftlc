#include "compare.h"
#undef LANES
#define LANES 6
#include "vec.h"
int after_compare() { return lanes(); }
