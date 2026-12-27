#include "user.h"
int a();
int main() { return a() + gen::twice() != 256 + 644; }
