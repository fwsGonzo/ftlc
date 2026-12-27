#include "box.h"
int four() { box::Box<4> b; const auto& c = b; b.parts().n = 4; return c.parts().n; }
