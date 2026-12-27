#define LEVEL 2
#include "wide.h"
int wide() { Wide w{}; return int(sizeof w / 4 + Gen<2>{}.lanes_of()) + lanes; }
