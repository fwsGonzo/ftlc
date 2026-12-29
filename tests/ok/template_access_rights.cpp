// Whether a private member can be used does not depend on who asks first: only on the template itself and its class.
#include <type_traits>
#include <utility>

template <class T, class = void> struct has_impl : std::false_type {};
template <class T> struct has_impl<T, std::void_t<decltype(std::declval<T&>().impl())>> : std::true_type {};
template <class T, class = void> constexpr bool impl_var = false;
template <class T> constexpr bool impl_var<T, std::void_t<decltype(std::declval<T&>().impl())>> = true;
template <class T, class = decltype(std::declval<T&>().impl())> int impl_default(int) { return 1; }
template <class T> int impl_default(...) { return 0; }
template <class T> requires requires(T& t) { t.impl(); } int impl_clause(int) { return 1; }
template <class T> int impl_clause(...) { return 0; }
template <class T, class = void> struct befriended : std::false_type {};
template <class T> struct befriended<T, std::void_t<decltype(std::declval<T&>().impl())>> : std::true_type {};

template <class T> int answers() {
    return has_impl<T>::value + impl_var<T> * 10 + impl_default<T>(0) * 100 + impl_clause<T>(0) * 1000;
}
template <int> class Private {
    int impl() { return 1; }
    template <class T> friend int answers_friend();
    template <class, class> friend struct befriended;
    template <class T, class = void> struct inside : std::false_type {};
    template <class T> struct inside<T, std::void_t<decltype(std::declval<T&>().impl())>> : std::true_type {};

public:
    int answers_member() {
        return has_impl<Private>::value + impl_var<Private> * 10 + impl_default<Private>(0) * 100 + impl_clause<Private>(0) * 1000;
    }
    friend int calls_inside(Private p) { return p.impl(); }
    static int own() { return inside<Private>::value; }
};
template <class T> int answers_friend() {
    return has_impl<T>::value + impl_var<T> * 10 + impl_default<T>(0) * 100 + impl_clause<T>(0) * 1000;
}

// The body of a class template is the same text for all its instances, but only one of them has the private member.
template <class T> class Vault {
    int secret() { return 1; }

public:
    template <class U> static constexpr bool opens = requires(Vault<U> v) { v.secret(); };
    template <class U> static bool tries(Vault<U>& v) { return requires { v.secret(); }; }
};

int main() {
    if (answers_friend<Private<1>>() || answers<Private<1>>() || Private<1>().answers_member()) return 1;
    if (Private<2>().answers_member() || answers<Private<2>>()) return 2;
    if (answers<Private<3>>() || answers_friend<Private<3>>()) return 3;
    if (calls_inside(Private<4>()) != 1 || !Private<4>::own() || !befriended<Private<4>>::value) return 4;
    Vault<char> other;
    if (!Vault<int>::opens<int> || Vault<int>::opens<char> || Vault<int>::tries(other)) return 5;
}
