// A template first instantiated in the body of a function defined as ns::f looks its names up in its own namespace.
#include <type_traits>
#include <utility>
namespace lib::detail {
template <class T, class C> constexpr auto fits() -> bool { return sizeof(T) == sizeof(C); }
template <class C> struct mapper {
    static auto map(long) -> long;
    template <class T, std::enable_if_t<std::is_class_v<T>, int> = 0>
    static auto map(T&) -> std::conditional_t<fits<T, C>(), char, short>;
};
template <class T, class C> using mapped = decltype(mapper<C>::map(std::declval<T&>()));
struct one { char c; };
struct two { char c[2]; };
}
namespace app {
int first(int);
struct S { int second(int); };
}
int app::first(int x) { return x + int(sizeof(lib::detail::mapped<lib::detail::one, char>)); }
int app::S::second(int x) { return x + int(sizeof(lib::detail::mapped<lib::detail::two, char>)); }
namespace app { auto third(int) -> S; }
auto app::third(int x) -> S { return x > 0 ? S{} : S(); }
int main() { return app::third(1).second(1) == 3 && app::first(1) == 2 && app::S().second(1) == 3 ? 0 : 1; }
