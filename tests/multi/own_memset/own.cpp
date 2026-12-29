extern "C" {
#include <string.h>
}
extern "C" void* memset(void* d, const int c, size_t n) { char* p = (char*)d; while (n--) *p++ = (char)c; return d; }
