typedef struct Ctx_s Ctx;
struct Ctx_s { char pad[8]; int v; };
static Ctx two = {{0}, 2};
static Ctx* create(void) { return &two; }
int old_value(void) { return create()->v; }
#include "late.h"
int late_value(void) { return value_of_late(); }
