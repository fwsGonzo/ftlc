#include "level.h"
int e1();
int e3();
int e4();
int main() {
    using namespace g;
    g::Level l = g::DFatal;
    return !(e1() == 15 && e3() == 105 && e4() == 209 && l == 2 && Last == 6 && Extra == 3 && id(DFatal) == 2
             && name(l)[0] == 'f' && id(Info) == 0);
}
