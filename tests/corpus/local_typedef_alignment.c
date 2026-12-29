// A typedef inside a function can have less or more alignment than its type, as one outside can.
#include <stdio.h>
typedef int outside __attribute__((aligned(1)));
struct A { char c; outside x; };
int main(void) {
    typedef int less __attribute__((aligned(1)));
    typedef int more __attribute__((aligned(16)));
    struct B { char c; less x; };
    struct C { char c; more x; };
    printf("%zu %zu %zu\n", sizeof(struct A), sizeof(struct B), sizeof(struct C));
    printf("%zu %zu\n", _Alignof(less), _Alignof(more));
    struct B b[3] = {{1, 2}, {3, 4}, {5, 6}};
    less *p = &b[2].x;
    printf("%d %d\n", *p, b[1].x);
}
