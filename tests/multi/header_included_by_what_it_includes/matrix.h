// matrix.h includes mat4.h, which includes matrix.h. The other file has mat4.h by way of map.h, and vec.h with it.
#pragma once
#include "vec.h"
#include "mat4.h"
namespace g { inline int det(mat m) { return m.a; } }
