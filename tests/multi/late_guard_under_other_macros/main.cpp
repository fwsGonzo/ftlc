// Each file has the macros of setup.h from another place, or with other values, when it reads vec.h.
#include "vec.h"
int plain(), wide(), after_setup(), after_compare(), after_quality();
int main() {
    if (lanes() != 44 || plain() != 44) return 1;
    if (wide() != 88) return 2;
    if (after_setup() != 22) return 3;
    if (after_compare() != 64) return 4;
    return after_quality() == 33 ? 0 : 5;
}
