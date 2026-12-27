#pragma once
#include "quality.h"
#include "compare.h"
static inline int lanes() { return LANES * 10 + compare_lanes(); }
