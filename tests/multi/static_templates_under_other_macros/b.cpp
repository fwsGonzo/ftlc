#define LEVEL 2
#include "level.h"
int a();
int c();
int main() { return !(a() == 11111111 && c() == 11111111 && sum() == 22222222); }
