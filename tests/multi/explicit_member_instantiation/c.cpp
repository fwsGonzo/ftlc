#include "m.h"
int a();
int main() {
    Machine<4> m;
    Timer<4> t;
    return !(m.setup(2) == 1212 && a() == 1126 && m.setup(1, true) == 22 && t.now() == 14 && t.inline_one() == 4);
}
