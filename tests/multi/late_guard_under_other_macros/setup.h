// The guard is not defined first, so this is no header that is read once, but text of the header that includes it.
#ifndef SETUP_H
#include <cstddef>
#define SETUP_VERSION 1
#define SETUP_H SETUP_VERSION
#ifdef WIDE
#define LANES 8
#else
#define LANES 4
#endif
#endif
