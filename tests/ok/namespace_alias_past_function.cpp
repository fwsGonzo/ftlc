// The name after `namespace a =` looks for namespaces only: a function or variable of that name does not hide one.
namespace app {
namespace reveal { inline int value() { return 7; } }
namespace gesture {
inline int reveal(int t) {
    namespace r = reveal;
    return r::value() + t;
}
inline int through_variable() {
    int reveal = 1;
    namespace r = reveal;
    return r::value() + reveal;
}
}
}
int main() { return app::gesture::reveal(1) != 8 || app::gesture::through_variable() != 8; }
