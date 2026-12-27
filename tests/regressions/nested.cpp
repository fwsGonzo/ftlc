#include <cstddef>
#include <type_traits>
int observed;
template <class T, std::size_t N> class Box {
    using size_type = std::size_t;
    class Inner {
      public:
        void mark(size_type n);
    };
    using Base = std::conditional_t<(N != 0), Inner, T>;
    struct Storage : Base {
        ~Storage() { Base::mark(N); }
    };
    Storage s;
};
template <class T, std::size_t N> void Box<T, N>::Inner::mark(size_type n) { observed = n; }
int main() {
    {
        Box<int, 3> b;
    }
    return observed != 3;
}
