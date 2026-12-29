// What templates ask about classes, and when. FTLC gave another answer to each of these once, most without a message.
// (Whose private members a template may use is in ok/template_access_rights.cpp.)
#include <algorithm>
#include <array>
#include <cstdio>
#include <functional>
#include <map>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

template <class T, class = void> struct has_size : std::false_type {};
template <class T> struct has_size<T, std::void_t<decltype(std::declval<const T&>().size())>> : std::true_type {};

// The initializer of a constexpr static member is read when something uses it: here the derived class is finished by then.
template <class D> struct Base {
    static constexpr bool sized = has_size<D>::value;
    static constexpr int bytes[] = {sizeof(D), 1};
    static constexpr const char* text = has_size<D>::value ? "sized" : "not sized";
    struct Inner { static constexpr bool sized = has_size<D>::value; };
    template <class T> struct Other { static constexpr bool both = has_size<D>::value && has_size<T>::value; };
};
template <class T> struct Vec : Base<Vec<T>> { int size() const { return 3; } T data[3]; };
template <class R> int count(const R& r) {
    if constexpr (has_size<R>::value) return r.size();
    else return -1;
}

// A concept with several arguments, and the class's own name with arguments.
template <class T, class U> concept SizedAs = requires(const T& t, U u) { u = t.size(); };
template <class D, int N = 1> struct Asks {
    static constexpr bool sized = SizedAs<D, int>, again = Asks<D, N>::sized || N < 1;
};
struct Asked : Asks<Asked> { int size() const { return 1; } };

// The body of operator() is read for the first time in a requires-expression, but not only for it.
template <class T> struct Scale {
    static constexpr double by = 2.5;
    auto operator()(T a) const { return a * by; }
};
template <class D> struct Shifts {
    static constexpr int by = has_size<D>::value ? 10 : 20;
    auto operator()(int a) const { return a + by; }
};
struct Shift : Shifts<Shift> { int size() const { return 1; } };
template <class F> concept TakesInt = requires(F f) { f(1); };
template <class F> auto apply(F f, int a) requires TakesInt<F> { return f(a); }

// Registered by a function that nothing calls.
template <class D> struct Registered { inline static bool done = D::enter(); };
struct Plugin : Registered<Plugin> {
    static bool enter() { return std::puts("plugin"), true; }
    void unused() { (void)done; }
};

static void late_members() {
    Vec<int> v;
    std::printf("%d %d %d %s %d %d\n", Vec<int>::sized, count(v), v.bytes[0], v.text, Vec<int>::Inner::sized,
                Base<Vec<char>>::Other<Vec<int>>::both);
    std::printf("%d %d %d %d\n", Base<Vec<long>>::sized, Vec<long>::sized, Asked::sized, Asked::again);
    std::printf("%g %d\n", apply(Scale<int>{}, 3), apply(Shift{}, 3));
}

// Other initializers are read with the class. They run when the program starts, in the order in which they are written.
template <int A, int B> struct Gcd { static constexpr int value = Gcd<B, A % B>::value; };
template <int A> struct Gcd<A, 0> { static constexpr int value = A; };
template <class T> struct Commas {
    static constexpr std::size_t size = std::tuple_size_v<std::tuple<T, std::pair<int, std::array<T, 3>>>>, two = 2;
    static constexpr bool less = sizeof(T) < 3, more = sizeof(T) > 3;
    inline static std::pair<int, T> pair = static_cast<std::pair<int, T>>(std::make_pair(1, T(2)));
};
template <class D> struct Mixed {
    static constexpr bool less = sizeof(D) < 3, same = std::is_same_v<std::pair<D, int>, std::pair<D, int>>;
    static constexpr bool more = sizeof(D) > 3, longer = sizeof(D) > 4;
};
struct Mix : Mixed<Mix> { int more_than_three; };
static void start_up() {
    std::printf("%d %d %d %d %d %d\n", Gcd<48, 36>::value, int(Commas<int>::size), int(Commas<int>::two), Commas<char>::less,
                Commas<int>::more, Commas<int>::pair.second);
    std::printf("%d %d %d %d\n", Mix::less, Mix::same, Mix::more, Mix::longer);
}

// noexcept and the initializers of members are for the finished class. So are member classes of a base class template.
template <class T> concept HasRun = requires(T t) { t.run(); };
struct Early {
    void before() noexcept(HasRun<Early>) {}
    struct In {
        int member = HasRun<Early> + has_size<Early>::value;
        void f() noexcept(has_size<Early>::value) {}
        void g(int a = HasRun<Early>) { std::printf("%d ", a); }
    };
    void run() {}
    int size() const { return 1; }
};
template <class D> struct Runs {
    int member = HasRun<D> + has_size<D>::value;
    Runs() noexcept(HasRun<D>) {}
    void inside() noexcept(has_size<D>::value) {}
    struct In {
        enum { runs = HasRun<D>, bytes = sizeof(D) };
        int get() const;
    };
    using Alias = In;
};
template <class D> int Runs<D>::In::get() const { return runs + 10; }
struct Runner : Runs<Runner> {
    void run() {}
    int size() const { return 1; }
    int more[3];
};

struct Never;  // is not defined anywhere, so nothing waits for it
template <class Tag> struct Tagged {
    void yes() noexcept(std::is_same_v<Tag, Never>) {}
    void no() noexcept(std::is_same_v<Tag, int>) {}
};

// noexcept on what is not a member function.
struct File {
    static constexpr bool quiet = false;
    friend void close(File&) noexcept(File::quiet) {}
    void (*closed)(int) noexcept(File::quiet) = nullptr;
    void on(void (*f)(int) noexcept(File::quiet)) { closed = f; }
};
static void closed(int n) { std::printf("closed %d\n", n); }
template <class T> struct Holder {
    T t;
    Holder() = default;
    Holder(Holder&&) noexcept(std::is_nothrow_move_constructible_v<T>) = default;
    Holder& operator=(Holder&&) noexcept(std::is_nothrow_move_assignable_v<T>) = default;
};
struct Tree { std::vector<Holder<Tree>> children; };
// The same trait about another class: that one is finished.
template <class T> struct can_go : std::bool_constant<noexcept(std::declval<T&>().go(1))> {};
template <class T> struct Wrap {
    T t;
    template <class U> int go(U u) noexcept(can_go<T>::value) { return t.go(u); }
};
struct Goes { int go(int i) { return i ? throw i : 1; } };

static void unfinished_classes() {
    std::printf("%d %d\n", noexcept(Tagged<Never>().yes()), noexcept(Tagged<Never>().no()));
    Early::In().g();
    std::printf("%d %d %d %d\n", Early::In().member, noexcept(Early().before()), noexcept(std::declval<Early::In&>().f()),
                HasRun<Early>);
    std::printf("%d %d %d\n", Runner().member, HasRun<Runner>, noexcept(std::declval<Runner&>().inside()));
    std::printf("%d %d %d\n", int(Runner::In::runs), Runner::In::bytes == sizeof(Runner), Runner::Alias().get());
    File file;
    file.on(closed), file.closed(1);
    Tree tree;
    tree.children.emplace_back();
    std::printf("%d %d %d\n", noexcept(close(file)), int(tree.children.size()), can_go<Wrap<Goes>>::value);
}

// A function that is declared after the template is found through its arguments only.
template <class T> constexpr bool can_later = requires(T t) { later(t); };
template <class T> int calls_later(T t) {
    if constexpr (requires { later(t); }) return later(t);
    return 0;
}
int later(int) { return 1; }
int later(Runner) { return 2; }

static void later_functions() {
    std::printf("%d %d %d %d\n", can_later<int>, can_later<Runner>, calls_later(1), calls_later(Runner()));
}

// Names that std has for variables, called through a using-directive.
namespace outer { inline namespace inner {
template <class T> int nothrow(T t) { return t; }
template <class T> int cerr(T t) { return t + 1; }
}}

static void names_of_variables() {
    using namespace outer;
    std::printf("%d %d\n", nothrow(3), cerr(3));
}

// Algorithms of std::ranges by their short names, with {} and members as arguments.
namespace short_names { using std::ranges::max_element; using std::ranges::stable_sort; }
using short_names::stable_sort;
struct Item { int rank, id; };

static void short_range_names() {
    using std::ranges::find;
    std::vector<Item> items{{2, 0}, {1, 1}, {2, 2}, {0, 3}};
    stable_sort(items, {}, &Item::rank);
    for (const Item& i : items) std::printf("%d ", i.id);
    stable_sort(items.begin(), items.end(), std::greater{}, &Item::id);
    auto sorted = [&](auto sort) { return sort(items), items[0].id; };
    std::printf("%d %d %d\n", items[0].id, find(items, 1, &Item::rank)->id, short_names::max_element(items, {}, &Item::rank)->id);
    std::printf("%d\n", sorted([](auto& v) { std::ranges::sort(v, {}, &Item::rank); }));
}

// std::tuple_size of a class that is only declared so far, which has it later through a concept.
struct Swapped;
using SwappedSize = std::tuple_size<Swapped>;
template <class T> concept Tupled = requires { typename T::tupled; };
template <Tupled T> struct std::tuple_size<T> : std::integral_constant<std::size_t, 2> {};
template <std::size_t I, Tupled T> struct std::tuple_element<I, T> { using type = int; };
struct Swapped {
    using tupled = void;
    int a, b;
    template <std::size_t I> int get() const { return I ? a : b; }
};

// Members defined outside through an alias of their class.
template <class T> struct WithAlias {
    class Real;
    using Alias = Real;
    class Real {
    public:
        Real(int k);
        Alias* self();
        template <class U> int plus(U u);
        struct Deep { int size(); };
        using Deeper = Deep;
        Deep deep;
        int n;
    };
    Real real{5};
};
template <class T> WithAlias<T>::Alias::Real(int k) : n(k) {}
template <class T> typename WithAlias<T>::Alias* WithAlias<T>::Alias::self() { return this; }
template <class T> template <class U> int WithAlias<T>::Alias::plus(U u) { return u + n; }
template <class T> int WithAlias<T>::Alias::Deeper::size() { return sizeof(T); }

static void alias_names() {
    WithAlias<int> o;
    std::printf("%d %d %d\n", o.real.self()->n, o.real.plus(1), o.real.deep.size());
}

static void tuple_sizes() {
    auto [x, y] = Swapped{1, 2};
    std::printf("%d %d %d\n", x, y, int(SwappedSize::value));
}

// The definition outside says how many elements there are.
template <class D> struct Listed {
    static const int list[];
};
template <class D> const int Listed<D>::list[] = {D::first, 2, 3};
struct List : Listed<List> { static constexpr int first = 1; };

static void array_bounds() { std::printf("%d %d\n", int(sizeof(List::list) / sizeof(int)), List::list[0]); }

int main() {
    late_members();
    start_up();
    unfinished_classes();
    later_functions();
    names_of_variables();
    short_range_names();
    tuple_sizes();
    alias_names();
    array_bounds();
}
