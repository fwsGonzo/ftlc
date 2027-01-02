#ifndef __cpp_threadsafe_static_init
#error off
#endif
#include "race.h"
int off();
int on() { return at_once([](std::atomic<int>& in) { static Meet m(in); }); }
int main() { return on() * 10 + off(); }
