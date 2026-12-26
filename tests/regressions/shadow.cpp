namespace Mode {}
namespace lib {
struct Base {
    struct Option {};
};
struct Mode : Base {};
} // namespace lib
template <class> struct Wrapper {};
struct User : Wrapper<lib::Mode::Option> {};
int main() { User u; }
