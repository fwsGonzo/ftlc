#include <functional>
enum class E { value };
int main() {
    std::function<int(E)> f = [](E) { return 7; };
    return f(E::value) != 7;
}
