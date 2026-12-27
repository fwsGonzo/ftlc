#include "setup.h"
#undef LANES
#define LANES 2
#include "vec.h"
int after_setup() { return lanes(); }
