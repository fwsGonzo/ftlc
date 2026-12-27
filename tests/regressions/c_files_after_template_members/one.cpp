#define DECLARATIONS_ONLY
#include "box.h"
int one() { box::Box<4> b; return b.parts().n + 1; }
