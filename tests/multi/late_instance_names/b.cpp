#include "m.h"
static int scale(int) { return 0; }
static int scale(char) { return 0; }
static int scale(long) { return 0; }
namespace { struct Tag { int v = 0; }; int hidden(int) { return 0; } }
int main() {
    Tag t;
    // (1: 10 + 7 + 2 + 1000 + 50 + W)
    return !(Late<2>::late(1) == 1071 && touch() == 1070 + 18 && Late<2>{}.each(1, 'c') == 18 && scale(1) + hidden(1) + t.v == 0);
}
