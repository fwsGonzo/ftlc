#include "n2.hpp"
namespace { using namespace Rules; int f(Act act) { return act == Starfall || act == Bask ? 2 : 1; } }
int main() { return f(Starfall) - 2; }
