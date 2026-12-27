#define LEVEL 1
#include "wide.h"
int narrow() { Wide w{}; return int(sizeof w / 4 + Gen<1>{}.lanes_of()) + lanes; }
