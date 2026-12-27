#include "lib.h"
struct Ctx { int v; };
static Ctx one = {1};
Ctx* create(void) { return &one; }
int value(const Ctx* c) { return c->v; }
