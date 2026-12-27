#include "beam.h"
int first();
namespace app { int second(); }
int main() {
    struct app::Beam b;
    return !(first() == 2 && app::second() == 23 && b.a + app::width(b) == 3 && sizeof(b) == 8);
}
