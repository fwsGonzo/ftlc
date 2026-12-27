#include "sub/again.h"
int take(const Box& b);
int main() { return take(Box{}) + User{}.use(Box{}) != 16; }
