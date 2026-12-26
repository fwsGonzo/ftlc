#include <vector>
#include <string>
#include <iterator>
struct Iter {
    using value_type = std::string;
    using reference = const value_type&;
    using pointer = const value_type*;
    using difference_type = std::ptrdiff_t;
    using iterator_category = std::bidirectional_iterator_tag;
    pointer p{};
    reference operator*() const { return *p; }
    Iter& operator++() {
        ++p;
        return *this;
    }
    Iter operator++(int) {
        Iter i = *this;
        ++*this;
        return i;
    }
    Iter& operator--() {
        --p;
        return *this;
    }
    Iter operator--(int) {
        Iter i = *this;
        --*this;
        return i;
    }
    bool operator==(Iter r) const { return p == r.p; }
    difference_type operator-(Iter r) const { return p - r.p; }
};
int main() {
    std::string a[] = {"a", "b"};
    std::vector<std::string> v;
    v.insert(v.end(), Iter{a}, Iter{a + 2});
    return v.size() != 2 || v[1] != "b";
}
