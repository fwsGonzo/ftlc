// std::print comes with <print> only: here a call finds the program's own, also by the argument's namespace.
#include <format>
#include <string>
namespace app {
template <class... A> struct pattern {
    const char* text;
    template <unsigned long N> consteval pattern(const char (&s)[N]) : text(s) {}
};
template <class T> struct same { using type = T; };
template <class... A> int print(typename same<pattern<A...>>::type, A&&...) { return 3; }
int run(std::string s) { return print("{}", s) + print("{}", std::string("x")); }
}
int main() { return app::run("a") == 6 && std::format("{}", 1) == "1" ? 0 : 1; }
