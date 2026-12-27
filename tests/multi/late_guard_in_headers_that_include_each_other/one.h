#ifndef ONE_H
#define ONE_H
#include "two.h"
#ifndef LEVEL
#define LEVEL 1
#endif
inline int one() { return two() + 1; }
#endif
