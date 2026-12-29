// <exception> brings <typeinfo>, as in other libraries.
#include <exception>
int main() {
    const std::exception& e = std::bad_exception();
    return typeid(e) == typeid(std::bad_exception) ? 0 : 1;
}
