#define LEVEL 1
#include "wide.h"
int narrow();
int wide();
int main() { return !(narrow() == 12 && wide() == 24 && sizeof(Wide) == 16 && Gen<3>{}.lanes_of() == 4); }
