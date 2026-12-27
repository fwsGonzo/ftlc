#define NDEBUG
#include "level.h"
int e1() { return g::DFatal * 10 + g::Last; }
const char* g::name(Level l) { return l == DFatal ? "error" : l == Fatal ? "fatal" : "other"; }
