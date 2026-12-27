#include "lib.h"
// old.c has a static function of its own with the name of a function in lib.h.
extern "C" int old_value(void);
extern "C" int late_value(void);
int main() { return value(create()) != 1 || old_value() != 2 || late_value() != 3; }
