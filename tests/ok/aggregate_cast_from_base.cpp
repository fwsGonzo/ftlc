// (T)base makes an aggregate T from its base, as T(base) and static_cast<T>(base) do.
struct Base { int index; };
struct Derived : Base { int next() { return index + 1; } };
struct More : public Base { int extra = 4; };
struct Converts;
struct Wide { int index; operator Converts() const; };
struct Converts : Base {};
Wide::operator Converts() const { return {{index * 2}}; }
template <class T> T made(int i) { return (T)Base{i}; }
int main() {
    Base b{5};
    Derived d = (Derived)b;
    if (d.next() != 6 || Derived(b).index != 5 || made<Derived>(2).index != 2) return 1;
    if (static_cast<More>(Base{4}).extra != 4 || ((More)Base{4}).index != 4) return 2;
    return ((Converts)Wide{3}).index == 6 ? 0 : 3;
}
