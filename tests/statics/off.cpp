#ifdef __cpp_threadsafe_static_init
#error on
#endif
#include "race.h"
int off() { return at_once([](std::atomic<int>& in) { static Meet m(in); }); }
